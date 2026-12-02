# AETERNUM — P1.4.1 / E1: audit delle risorse geografiche, ambientali e climatiche (2 novembre 2026)

Fase di **solo audit**. Non ho modificato:
- codice del gioco;
- regole e `military.json`;
- salvataggi;
- dati del mondo.

`environment.json` non esiste.

Ho scritto script temporanei, fuori dal gioco, per misurare i dati. Sono copiati con i risultati in `artifacts/environment-e1/`, mentre i campioni scaricati restano fuori dal repository. Catalogo delle fonti, licenze e attribuzioni: [MILITARY_ENVIRONMENT_DATA_SOURCES.md](MILITARY_ENVIRONMENT_DATA_SOURCES.md).

**Convenzioni:**
- **[V]** verificato su una pagina o un documento ufficiale (citazione nel catalogo);
- **[M]** misurato da me sui dati, con lo script indicato;
- **[S]** stima;
- **[I]** ipotesi o interpretazione;
- **[NV]** non verificabile.

Le soglie proposte sono **scelte di progetto da approvare**, salvo dove è citata una fonte.

**Sintesi:**
- **ETOPO 2022 resta la base giusta.** Sulla terra è costruito da Copernicus GLO-30 e da FABDEM [V], e infatti coincide con Copernicus entro pochi metri [M].
- **Copernicus GLO-90 serve solo per la quota dei passi.** Una sella stretta a 30″ esce sbagliata di quasi 90 m [M].
- **HydroRIVERS non è utilizzabile.** La sua licenza è un contratto con l'utente finale (EULA) incompatibile con la redistribuzione [V]. Lo sostituiscono i fiumi di Natural Earth già nel gioco, più le larghezze misurate di GRWL (CC BY 4.0).
- **Il terreno va descritto con quote per provincia**, non con una classe unica: 184 delle 593 province misurate non hanno nessuna classe sopra il 60 % [M].
- **Per il 1444–1500 esiste una sola fonte climatica globale**, ModE-RA (mensile, 1,8°). Il clima del gioco deve restare una climatologia moderna dichiarata come tale.

---

## 1. Stato dei dati esistenti

| Dato | Dove | Stato [M] |
|---|---|---|
| Province | `data/world/provinces/{mondo,italia_pilota}` | 2.934 (2.888 + 46), geometrie Natural Earth admin-1 «modern_reference» |
| Collegamenti | grafo topologico (`aeternum_provinces graph`) | **7.103 confini terrestri** (lunghezza del confine comune inclusa), più 98 contatti puntuali, 380 di prossimità e 2 stretti; il gioco usa solo i confini terrestri |
| Fiumi | `ne_10m_rivers_lake_centerlines` (1.455 elementi, 256.386 vertici), `ne_50m_…` (462) | attributi: `scalerank` 0–10, `featurecla`, `name`, `min_zoom`; **nessuna portata né larghezza**; usati solo per il disegno |
| Regioni fisiche | `ne_10m_geography_regions_polys` | 1.047 poligoni: 222 catene, 72 altipiani, 30 pianure, 58 deserti, 4 tundre, 3 zone umide |
| Rilievo ombreggiato | `SR_50M`, `NE2_50M_SR` | immagini, non quote (`raster.hpp`: «It reads no elevation or depth as numbers») |
| Quote ETOPO 2022 | solo nel prototipo Godot (`prototype/godot4-render/.data/raw/`, fuori dal repository) | estratti a 30″ e 60″ per −10…30° E, 34…56° N (87 + 31 MB a 30″); licenza già registrata in `ASSETS_LICENSES.md` |
| Clima, vegetazione, strade | — | **assenti** |

**Dimensione delle province [M]:**
- mediana 9.039 km²; 90° percentile 100.165 km²;
- 525 province oltre 50.000 km², 16 oltre un milione;
- la più grande è l'Antartide, con 12,2 milioni di km².

Una provincia grande contiene inevitabilmente pianure e montagne: lo conferma il §8.

**Cosa può già fare il codice [M]:**
- `geodata/raster.cpp` legge TIFF non compressi a 8 bit in strisce. I GeoTIFF moderni (COG con compressione DEFLATE, a 32 bit in virgola mobile, in tessere) **non sono letti**.
- La libreria `stb` già in `third_party` contiene un decompressore DEFLATE [I: va verificato che l'interfaccia sia esposta]. Un lettore completo è piccolo: quello scritto per l'audit (`artifacts/environment-e1/scripts/tiff.js`, circa 90 righe) legge Copernicus, WorldCover e Köppen.

## 2. Fonti ufficiali

Tutti gli URL, le citazioni testuali e i testi di attribuzione sono nel [catalogo](MILITARY_ENVIRONMENT_DATA_SOURCES.md).

**Pagine non raggiungibili [NV]:**
- data.bris.ac.uk (licenza ufficiale di FABDEM);
- HYDE 3.3 (blocco anti-bot);
- tambora.org;
- GPL FAQ (HTTP 429);
- la pagina UNEP «Mountains of the World»;
- la matrice completa della Tabella 2 di Meybeck (testo illeggibile).

## 3. Licenze

| Fonte | Licenza | Uso commerciale | Redistribuire statistiche derivate | Obblighi |
|---|---|---|---|---|
| ETOPO 2022 | CC0 1.0 [V] | sì [V] | sì | citazione DOI; nota di rischio su FABDEM (catalogo §1) |
| Copernicus GLO-30 / GLO-90 (licenza «F») | licenza Copernicus [V] | sì (nessuna esclusione) [V] | sì [V art. 4] | testo 6(b), clausola di non responsabilità 6(c), nessun avallo ufficiale |
| Copernicus EEA-10 | accesso ristretto [V] | — | — | non accessibile |
| SRTM, ASTER GDEM | CC0 / «without restriction» [V] | sì | sì | nessun avallo NASA |
| FABDEM | non commerciale [V]; CC BY-NC-SA 4.0 [NV] | **no** | **no** | — |
| ESA WorldCover | CC BY 4.0 [V] | sì | sì | attribuzione e citazione |
| HydroRIVERS, HydroBASINS (HydroSHEDS v1) | **contratto proprietario** [V] | sì, ma… | **solo con un contratto con l'utente finale altrettanto protettivo, senza reverse engineering, con registro degli utenti** [V] | incompatibile con un progetto open source [I] |
| Natural Earth | pubblico dominio [V] | sì | sì | nessuno |
| GRWL | CC BY 4.0 [V] | sì | sì | citazione |
| MERIT Hydro | CC BY-NC 4.0 **oppure** ODbL 1.0 [V] | sì, con ODbL | sì, sotto ODbL (condivisione allo stesso modo) | — |
| GMBA v2 | CC BY 4.0 [V] | sì | sì | citare articolo e dataset |
| Köppen-Geiger 2018 e 2023 | CC BY 4.0 [V] | sì | sì | citazione |
| ERA5-Land | CC BY (dal 2 luglio 2025) [V] | sì | sì | attribuzione Copernicus |
| NOAA 20CRv3 | pubblico dominio NOAA PSL [V] | sì | sì | ringraziamento, nessun avallo |
| ACRE | «freely available», nessuna licenza [V] | non chiaro | non chiaro | — |
| ModE-RA, EKF400 | CC BY 4.0 [V] | sì | sì | citazione |
| Luterbacher, Pauling, OWDA (NCEI) | licenza `null` [V] | **non chiaro** | non chiaro | chiedere agli autori o a NCEI |
| HadCET | Open Government Licence [V] | sì | sì | citare la fonte |
| Euro-Climhist | uso personale e didattico [V] | **no** | **no** | — |
| OpenStreetMap | ODbL 1.0 [V] | sì | **solo sotto ODbL**, offrendo il database o il metodo (§4.6) [V] | attribuzione nei crediti |
| HYDE 3.2 | CC0 [V] | sì | sì | — |
| KK10 | CC BY 3.0 [V] | sì | sì | citazione |
| LUH2 | **non trovata** [NV] | ? | ? | — |

**Due lezioni:**
1. «Gratuito per uso commerciale» non significa redistribuibile: HydroSHEDS lo dimostra.
2. Una licenza dichiarata dal fornitore (ETOPO CC0) può contenere fonti più restrittive (FABDEM): va registrata come rischio residuo.

## 4. Copertura geografica

| Fonte | Copertura |
|---|---|
| ETOPO 2022 | globale, terre e mari [V] |
| Copernicus GLO-90 | globale [V]; GLO-30 con alcune tessere non rilasciate [V] |
| SRTM | solo 60° N – 56° S [V]: esclude Scandinavia settentrionale, Russia artica, Alaska e Canada artico, regioni del gioco |
| ASTER | 83° N – 83° S [V] |
| FABDEM | 60° S – 80° N [V] |
| WorldCover | globale, terre [V] |
| HydroRIVERS | globale, qualità «significantly inferior» oltre 60° N [V] |
| GRWL | fiumi larghi almeno circa 30 m [I: dal titolo del metodo, la pagina non dichiara una soglia]; nell'estratto europeo trova un abbinamento per 84 dei 92 fiumi di Natural Earth [M] |
| Köppen-Geiger | globale, terre [V]; 14 province (isolette e microstati come Monaco e Tuvalu) non contengono nessuna cella da 0,083° [M] |
| ERA5-Land | globale, solo terre [V] |
| ModE-RA | globale, ma prima del 1800 l'emisfero sud è «sparse» [V] |
| Luterbacher, Pauling, OWDA | solo Europa e Mediterraneo [V] |
| 20CRv3 | globale, dal 1806 solo come estensione sperimentale [V] |

## 5. Risoluzione

| Fonte | Risoluzione | Adatta a |
|---|---|---|
| ETOPO 2022 | 15″, 30″, 60″ [V] | 30″ (circa 0,9 km) per le statistiche provinciali, come nella definizione di Kapos su GTOPO30 |
| Copernicus GLO-90 / GLO-30 | 3″ / 1″ [V] | quota dei passi |
| WorldCover | 10 m [V]; panoramiche interne fino a 1:64 [V] | percentuali provinciali dalla panoramica a circa 74 m (§9) |
| GRWL | 30 m [V] | larghezza dei fiumi |
| Köppen-Geiger 2018 | 0,0083°, 0,083°, 0,5° [V] | 0,0083° (circa 1 km) per le quote delle classi; 0,083° basta per province sopra circa 100 km² |
| ERA5-Land | 0,1° [V] | climatologie mensili per provincia |
| ModE-RA | circa 1,8°, mensile [V] | anomalie di grande scala, non meteo locale |

## 6. Qualità

**ETOPO e Copernicus a confronto [M].** Ho confrontato ETOPO a 30″ con Copernicus GLO-90 mediato sulle stesse celle: 10 tessere, 132.011 celle (`results/etopo_vs_copernicus.json`).
- **Differenza complessiva:** Copernicus è più alto di 3,2 m in media, con uno scarto quadratico di 7,5 m.
- **Montagne:** le tessere alpine danno 12,3 m di scarto quadratico, con un massimo di 184 m su una singola cella.
- **Boschi e città:** effetto modesto. Nelle Landes boscose lo scarto è di 2,5 m, nei Paesi Bassi urbanizzati di 4,9 m.
- **Lettura:** a scala di cella ETOPO equivale a Copernicus mediato. Il carattere di modello di superficie di Copernicus (vegetazione ed edifici) qui pesa pochi metri, coerentemente con l'uso di FABDEM in ETOPO [V].

**Kapos sull'Europa [M].** È una definizione larga: la classe 6 (300–1.000 m con 300 m di dislivello locale) comprende colline che nel gioco non si vorranno trattare come Alpi. Va usata a classi, non come sì/no (§8).

**Natural Earth [M].** Errori misurati al §8. Il rango cartografico dei fiumi non misura la loro dimensione (§10).

**ModE-RA [V].** Fra il 1421 e il 1657 si basa solo su proxy e documenti. Dove non assimila nulla coincide quasi con il modello, e la precipitazione è debole.

**20CRv3, 1806–1835 [V].** Assimila solo la pressione. Temperature del mare e ghiacci vengono da climatologie. È poco affidabile per il meteo giornaliero.

## 7. Confronto altimetrico

Campione di 22 province coperte almeno al 25 % dalle 10 tessere Copernicus scaricate: Alpi, Meseta, Balcani, Algeria, Pianura Padana, Ungheria, Landes, Paesi Bassi, Foresta Nera. Le statistiche provinciali coincidono entro pochi metri [M].

| Provincia | Media ETOPO / Copernicus | 90° percentile ETOPO / Copernicus | Massimo di cella ETOPO | Vetta a 3″ Copernicus |
|---|---|---|---|---|
| Tirolo (35 % coperto) | 1.672 / 1.675 | 2.513 / 2.514 | 3.233 | 3.468 |
| Soria | 1.087 / 1.088 | 1.235 / 1.237 | 2.045 | 2.131 |
| Kjustendil | 929 / 933 | 1.333 / 1.338 | 2.132 | 2.244 |
| Boumerdès | 157 / 157 | 372 / 373 | 800 | 879 |
| Flevoland | 0 / 0 | 0 / 0 | 4 | 27 |
| Landes | 88 / 90 | 128 / 130 | 157 | 172 |

**Passi: dove la risoluzione conta [M].** Sul collegamento Tirolo–Verona (`verona` comprende il Trentino-Alto Adige):
- **ETOPO a 30″:** la cella del Brennero vale **1.456 m**, contro i 1.370 m reali. La sella stretta si perde nella media della cella.
- **Copernicus GLO-90:** campionando il confine ogni circa 40 m, il punto più basso fra 11° e 12° E è a **1.365 m (11,502° E, 47,00° N), cioè il Brennero**.

**Conclusione:**
- ETOPO resta la fonte per le **province**, ed è già approvata.
- Copernicus GLO-90 è utile **solo come integrazione per la quota del passaggio sui collegamenti montani** (§13). Va scaricato solo per le tessere attraversate dai confini montani, non globalmente.

**Altre fonti altimetriche:**
- **SRTM** non aggiunge nulla e si ferma a 60° N.
- **ASTER** ha artefatti noti [V] e non aggiunge nulla.
- **FABDEM** è già dentro ETOPO ed è non commerciale.
- **Nessuna alternativa** ha un vantaggio concreto.

## 8. Classificazione del terreno

**Riproduzione dell'analisi di P1.4.1 [M].** Lo script originale, rieseguito senza modifiche (`scripts/p141_terrain_probe.js`), dà un'uscita **identica byte per byte**:
- 543 province;
- 24 «montagne» fuori dai poligoni di Natural Earth;
- 39 pianure dentro.

Quel confronto però non aveva un riferimento indipendente: misurava disaccordi, non errori.

**Analisi nuova [M]** (`scripts/e1_terrain.js`):
- 593 province interamente nell'estratto (insiemi mondo e Italia);
- tutte le celle a 30″, non un campione a 0,05°;
- per ogni cella: pendenza e dislivello locale nel raggio di 7 km.

**Riferimento documentato:** la definizione di montagna di **Kapos et al. 2000 / UNEP-WCMC**, classi 1–6 (soglie [V] nel catalogo), applicata cella per cella su dati a 30″ come l'originale su GTOPO30. Una provincia è «montuosa» se almeno il 50 % delle sue celle è montagna secondo Kapos. La sensibilità al 30 % e al 70 % è in `results/evals.json`.

| Metodo (soglia di riferimento 50 %) | Montuose prese | Falsi positivi | Falsi negativi | Accuratezza |
|---|---:|---:|---:|---:|
| 1. Poligoni Natural Earth «Range/mtn» (≥ 30 % della provincia) | 147 | **80** | **79** | 0,73 |
| 2a. Solo quota media (≥ 1.000 m) | 36 | 2 | **190** | 0,68 |
| 2b. Quota, regola di P1.4.1 (90° percentile ≥ 1.500 o media ≥ 900) | 66 | 7 | 160 | 0,72 |
| 3a. Meybeck (montagna su celle di 30′, ≥ 50 %) | 177 | 18 | 49 | 0,89 |
| 3b. Quota + rugosità (dislivello medio a 7 km > 300 m con media ≥ 300 m, oppure 90° percentile ≥ 2.500 m) | 226 | 58 | 0 | 0,90 |

**Avvertenza:** il metodo 3b usa le stesse grandezze del riferimento (riassunte per provincia), quindi è in parte circolare. Il suo risultato dice solo che le statistiche provinciali bastano a riprodurre la definizione cella per cella. Il dato indipendente è il cattivo esito dei metodi 1 e 2.

**Lettura degli errori [M]:**
- **Natural Earth sbaglia in entrambe le direzioni:**
  - Boumerdès, costa algerina: 97 % dentro l'Atlante per Natural Earth, 17 % di montagna per Kapos;
  - Veliko Tărnovo: 82 % dentro i Balcani per Natural Earth, 29 % per Kapos;
  - Kjustendil e Smoljan: 0 % per Natural Earth, 100 % per Kapos.
- **La sola quota non vede le montagne basse e rugose** (190 falsi negativi): Appennino, Balcani, Atlante sotto i 1.000 m.
- **Meybeck chiama «montagna» anche Soria, Ávila e Teruel** (88–93 %). Le sue celle di 30′ (circa 55 km) contengono sempre una sierra. **La scala di 30′ è troppo grossolana** per province di 10.000 km².

**Proposta: quattro classi per cella, riassunte in quote per provincia.** Tutte le soglie vengono dalle fonti citate:
- **montagna:** Kapos classi 1–5;
- **rilievo basso o collina:** Kapos classe 6;
- **altopiano:** non montagna e quota ≥ 500 m, la soglia di quota degli altipiani di Meybeck;
- **pianura:** il resto.

| Provincia | Montagna | Collina | Altopiano | Pianura |
|---|---:|---:|---:|---:|
| Soria (Meseta) | 0,36 | 0,06 | **0,58** | 0 |
| Valladolid (Meseta) | 0 | 0 | **1,00** | 0 |
| Madrid | 0,19 | 0,24 | 0,55 | 0,01 |
| Tirolo | **0,86** | 0,14 | 0 | 0 |
| Kjustendil (altipiani balcanici) | 0,39 | **0,61** | 0 | 0 |
| Boumerdès (costa algerina) | 0 | 0,17 | 0 | **0,83** |
| Sétif (Alti Piani algerini) | 0,34 | 0,35 | 0,30 | 0 |
| Veliko Tărnovo (colline bulgare) | 0 | 0,28 | 0 | **0,71** |
| Vallonia | 0 | 0,07 | 0,05 | 0,88 |
| Baviera | 0,04 | 0,17 | 0,23 | 0,56 |

**Conseguenze [M]:**
- **184 province su 593 (31 %)** non hanno nessuna classe sopra il 60 %;
- **259 (44 %)** hanno fra il 20 e l'80 % di celle montane secondo Kapos.

Una classe unica per provincia sarebbe sbagliata per un terzo delle province. Vanno conservate le **quote delle classi**. Le «catene montuose» non sono una proprietà della provincia ma del **collegamento** (§13). Per i nomi delle catene si può usare GMBA v2 (CC BY 4.0), come integrazione facoltativa.

**Limiti:**
- Kapos è stato pensato per la biodiversità e la classe 6 è larga.
- Il dislivello a 7 km è calcolato con un cerchio approssimato sulla griglia.
- Le soglie di Meybeck sono tarate su 30′ [V].
- I risultati valgono per l'Europa e il Mediterraneo (−10…30° E, 34…56° N). **Non li generalizzo al mondo:** la verifica globale richiede ETOPO globale, cioè l'importazione di E2.

## 9. Vegetazione

**WorldCover, campione N45E009 [M]** (45–48° N, 9–12° E: Alpi centrali, Lombardia, Veneto), 11 province coperte almeno al 50 % (`results/worldcover_sample.json`):
- **Tirolo:** alberi 44 %, praterie 34 %, nudo o rado 9 %, neve e ghiaccio 6 %, muschi e licheni 5 %.
- **Mantova:** coltivazioni 60 %, praterie 22 %, urbano 7 %, alberi 9 %.
- **Grigioni:** praterie 42 %, alberi 31 %, nudo o rado 12 %, neve e ghiaccio 6 %.
- **Panoramica contro risoluzione piena:** fra la panoramica a circa 74 m e quella a circa 20 m le quote differiscono al massimo di **1,5 punti** (in media 0,14). Per le percentuali provinciali basta circa 1/64 dei dati.

**Il problema non è tecnico ma storico:** WorldCover descrive il 2021.

| Classe WorldCover | Uso proposto | Motivo |
|---|---|---|
| Neve e ghiaccio, nudo o roccia, muschi e licheni, acque permanenti | **sì**, come terreno fisico | cambiano poco in quattro secoli [I]; ghiacciai più estesi durante la Piccola era glaciale, quindi il dato moderno è un **minimo** |
| Zone umide erbacee | solo come **minimo** | molte paludi del 1444 sono state bonificate (Paludi Pontine, Fens, Polesine…) [I]; il dato moderno le sottostima |
| Alberi, arbusti, praterie, coltivazioni | **no, come stato del 1444** | il disboscamento e l'agricoltura sono cambiati; usarli sarebbe una ricostruzione non documentata |
| Urbano | **no** | moderno |

**Foreste storiche [V]:**
- **KK10 e HYDE** danno solo l'uso umano del suolo: nessuna foresta.
- **LUH2** distingue la foresta primaria e secondaria dal 850, a 0,25°, ma la **licenza non è stata trovata**.

Due possibilità, da decidere:
- (a) nessuna foresta nel movimento finché una fonte storica non è verificata;
- (b) una «foresta potenziale» dichiarata come tale, ottenuta come rapporto «alberi moderni più coltivi e praterie su suolo forestale» [I, non raccomandata].

## 10. Idrografia

**Fiumi di Natural Earth e larghezze GRWL [M]** (`scripts/e1_rivers.js`, `results/rivers_ne_vs_grwl.json`), nell'estratto europeo:
- 92 fiumi di Natural Earth;
- 84 hanno un abbinamento con GRWL per almeno il 30 % dei vertici;
- gli 8 senza abbinamento sono i rami del delta del Danubio, Schelda, Sakarya, Ofanto e piccoli corsi.

| Fiume | Rango Natural Earth | Larghezza mediana GRWL | 90° percentile |
|---|---:|---:|---:|
| Reno (Rhine, tratto renano) | 4 | 351 m | 381 m |
| Danubio (Donau, nell'estratto) | 2 | 225 m | 339 m |
| Vistola | 5 | 270 m | 447 m |
| Po | **6** | 214 m | 365 m |
| Sava | 7 | 214 m | 405 m |
| Mosella | 7 | 130 m | 150 m |
| Inn | 8 | 123 m | 257 m |
| Meno | 8 | 94 m | 94 m |
| Reno alpino (Rhein) | **4** | 84 m | 84 m |
| Adige | 8 | 74 m | 74 m |
| Mur | 6 | 60 m | 214 m |

**Conclusione [M]:**
- Il **rango cartografico non misura la dimensione**: il Po ha rango 6 e il Reno alpino rango 4.
- La **larghezza misurata** distingue invece il Reno o il Danubio da un torrente.
- **Limite:** l'abbinamento usa la vicinanza (fino a circa 10 km). Nei tratti con affluenti vicini può prendere la larghezza sbagliata. L'importazione dovrà abbinare lungo il tracciato.

**HydroRIVERS [V]:**
- attributi ricchi: portata media, ordini di Strahler, area drenata;
- 8.477.883 tratti, globale 544–618 MB, Europa 68–71 MB;
- **nessun attributo di navigabilità**;
- la licenza (§3) ne impedisce l'uso nei dati distribuiti.

**Navigabilità [V]:** nessuna fonte libera la dà come dato storico. Va ricavata (larghezza o portata) e dichiarata come stima, oppure documentata a mano per i grandi fiumi.

**HydroBASINS:** non serve. Bacini e spartiacque si ricavano dalle quote. Inoltre ha la stessa licenza di HydroRIVERS.

**MERIT Hydro:** offre l'area drenata (ODbL). È un'alternativa a GRWL solo se si accetta la condivisione allo stesso modo sulla tabella dei fiumi.

## 11. Clima moderno

**Köppen-Geiger 2018, tutte le 2.934 province [M]** (`scripts/e1_koppen.js`, 0,083°, `results/provinces_koppen.json`):
- **998 province (34 %)** hanno almeno due classi sopra il 20 %;
- 1.443 hanno almeno due classi sopra il 10 %;
- in 295 la classe prevalente è sotto il 50 %.

**Lisbona, Mosca e il Brennero sono diversi [M]:**
- Lisbona: Csb 69 %, Csa 31 %;
- Mosca: Dfb 100 %;
- Tirolo: ET 38 %, Dfc 33 %, Dfb 29 %.

**Conseguenza:** per provincia si conservano le **quote delle prime classi** e la confidenza media del dataset (fornita da Beck 2018), non una classe sola.

**Köppen 2023 [V]:**
- stesse 30 classi;
- mappe per 1901–1930, 1931–1960, 1961–1990 e 1991–2020;
- versione corretta il 14 gennaio 2026.

La mappa **1901–1930** è la più vicina a un clima preindustriale, ma resta un clima del Novecento, non del 1444. Cambiare la fonte approvata richiede una decisione (§22).

**ERA5-Land [V]:**
- variabili utili: temperatura a 2 m, precipitazione, altezza e copertura della neve, acqua del suolo (per il fango);
- **nessuna variabile «gelo»**: i giorni di gelo richiedono i dati orari, oppure una relazione con la temperatura media mensile da documentare;
- **uso proposto:** solo per tarare le formule stagionali di E3 e per una climatologia mensile 1991–2020 per provincia (12 valori per variabile); il dataset non va distribuito.

**È una rianalisi moderna:** va dichiarata come «clima di riferimento 1991–2020», non come clima storico.

## 12. Ricostruzioni climatiche storiche

| Periodo | Che cosa esiste [V] | Tipo |
|---|---|---|
| 1444–1500 | **solo ModE-RA** (globale, mensile, 1,8°) e OWDA (siccità estiva europea, licenza non chiara) | paleo-rianalisi; ricostruzione da anelli degli alberi |
| 1500–1600 | più Luterbacher (temperatura) e Pauling (precipitazione), europee e stagionali, con licenza non chiara | ricostruzioni |
| 1600–1806 | più EKF400 (2°, superato da ModE-RA) e HadCET (un punto, dal 1659) | paleo-rianalisi; osservazioni dirette |
| 1806–1821 | più 20CRv3, **solo come estensione sperimentale** (75 km, ogni 3 ore; solo pressione; mari e ghiacci da climatologie) | rianalisi |

**Che cosa si può fare onestamente [I]:**
1. La **base** resta una climatologia moderna (§11), dichiarata come tale.
2. Le **anomalie stagionali di un anno** (estate fredda, inverno rigido) si possono ricavare da ModE-RA. Hanno senso **solo a grande scala**: 1,8° equivale a una cella per diverse province europee.
3. **Non** si possono ricavare condizioni giornaliere: prima del 1806 non esiste nessun meteo giornaliero globale. Il «tempo del giorno» nel gioco resterà una funzione deterministica della stagione, eventualmente spostata dall'anomalia dell'anno.
4. Dove ModE-RA non assimila nulla (emisfero sud prima del 1800, gran parte dei mari) l'anomalia va **dichiarata assente**, non inventata.

ACRE non è un dataset: ha recuperato le osservazioni che alimentano 20CR e non serve direttamente. Euro-Climhist è escluso per licenza.

## 13. Analisi dei collegamenti

Ho misurato i **1.486 collegamenti** fra province interne all'estratto, su 7.103 [M] (`results/links_terrain.json`). Il confine comune è ricavato dalle geometrie: vertici a meno di circa 1,5 km dall'altra provincia, in mediana 35 per collegamento.

**Quota minima sul confine.** Stima il passaggio più basso fra le due province.

| Quota minima sul confine | Collegamenti |
|---|---:|
| < 250 m | 936 |
| 250–500 m | 257 |
| 500–1.000 m | 197 |
| 1.000–1.500 m | 53 |
| 1.500–2.000 m | 29 |
| ≥ 2.000 m | 14 |

**Esempi credibili [M]:**
- Tirolo–Baviera: 470 m (valle dell'Inn a Kufstein);
- Tirolo–Carinzia: 626 m (valle della Drava);
- Alte Alpi–Torino: 1.783 m. Il punto sul confine non è stato abbinato a un valico noto: è da verificare in E2 con GLO-90.

**Confine lungo un fiume** (quota di vertici a meno di 3 km da un fiume di rango ≤ 7):
- 114 collegamenti hanno almeno metà del confine su un fiume, per esempio il Reno fra Baden e Alsazia (100 %) e la Mur e la Drava fra Croazia e Ungheria.
- La linea fra i centri attraversa un fiume di Natural Earth in 536 collegamenti, uno di rango ≤ 4 in 94.

**Catene:**
- 660 collegamenti hanno almeno metà del confine in celle montane secondo Kapos;
- 95 hanno anche la quota minima ≥ 1.000 m: sono i **valichi di catena**.

**Limiti misurati [M]:**
- **Il passaggio più basso non è sempre il valico storico.** Sul confine Tirolo–Verona il minimo a 30″ è in Val Pusteria (12,35° E), non al Brennero. È geograficamente corretto, perché il confine fra le due province scende anche lì.
- **A 30″ le selle strette sono sopravvalutate** (Brennero 1.456 contro 1.370 m), mentre con GLO-90 il Brennero è corretto (§7).
- **I vertici di Natural Earth sono radi.** Il confine va campionato fitto, non solo nei vertici.
- **La linea fra i centri approssima il percorso:** i fiumi interni a una provincia vengono contati se cadono sul tratto.

**Che cosa conservare per collegamento (proposta):**
- quota minima del confine (da GLO-90 sui confini montani, altrimenti da ETOPO);
- mediana e massimo del confine;
- dislivello dalla mediana di ciascuna provincia;
- quota montana del confine (Kapos);
- quota del confine lungo un fiume, con la larghezza GRWL del fiume;
- fiumi attraversati dalla linea, con la larghezza massima;
- per ogni campo, lo stato del dato (§14).

## 14. Metodologia di associazione alle province

**Passi riproducibili, tutti offline:**
1. **Rasterizzazione delle province:** per ogni raster si calcolano le celle con centro dentro il poligono (scansione per righe, come negli script dell'audit). Le province sotto una cella (26 su 2.934 a 0,083°, poche a 30″) prendono la cella più vicina, marcata «derivato».
2. **Statistiche per provincia:**

| Gruppo | Campi | Fonte |
|---|---|---|
| Quote | media, minima, massima, percentili 10, 50 e 90 | ETOPO 30″ |
| Rilievo | dislivello medio a 7 km, pendenza media | ETOPO 30″ |
| Terreno | quote di montagna, collina, altopiano e pianura (§8) | ETOPO 30″ |
| Superficie fisica | quote di neve e ghiaccio, roccia, acqua, zone umide (§9) | WorldCover |
| Clima | prime tre classi Köppen con quota, confidenza media | Köppen-Geiger |
| Clima mensile | 12 mesi di temperatura media, precipitazione e neve | ERA5-Land 1991–2020, se approvato |
| Costa | distanza dalla costa | funzione esistente `coast_distance`, estesa alla terra |
| Qualità | celle valide, copertura | — |

3. **Collegamenti:** confine comune ricavato dalle geometrie, campionato ogni circa 100 m (§13).
4. **Stato di ogni campo:** un codice a 2 bit.

| Codice | Stato | Significato |
|---|---|---|
| 0 | mancante | nessun dato: il gioco usa il valore neutro, fattore 1 |
| 1 | stimato | per esempio la navigabilità o la «foresta potenziale» |
| 2 | derivato | calcolato da una fonte con un metodo documentato (la maggior parte) |
| 3 | verificato | confrontato con una fonte indipendente, per esempio la quota del Brennero |

5. **Nessun valore inventato:** dove la fonte non copre (isolette senza cella Köppen, mari) il campo è «mancante».
6. **Province estese:** si conservano le distribuzioni (quote delle classi, percentili), non una classe unica. Le regole di movimento (E4) useranno la quota del tratto attraversato, cioè il collegamento, più che la media della provincia.

## 15. Architettura futura

Non implementata.

```
data/geo/env_sources.json   manifesto: URL, versione, licenza, SHA-256 di ogni file sorgente
scripts/fetch_environment   scarica solo i file del manifesto, verifica gli SHA-256
aeternum_import environment C++, nell'importatore esistente:
   lettura GeoTIFF (DEFLATE/PackBits, predittori, tessere, panoramiche) — decompressione con
   la libreria stb già presente [I], nessuna dipendenza nuova; nessun GDAL nel gioco
   rasterizzazione delle province, statistiche, collegamenti, validazione
   → data/geo/build/environment.aeenv   tabella binaria versionata (province + collegamenti)
   → data/geo/build/environment_report.txt   rapporto: copertura, campi mancanti, SHA-256
gioco: legge solo environment.aeenv (nessun raster, nessuna libreria GIS)
```

**Scelte:**
- **Interi a virgola fissa** (metri, millesimi, decimi di grado): stesso determinismo della simulazione attuale.
- **Impronta SHA-256 della tabella**, come per la mappa (`world.aegeo`). Un salvataggio fatto con un'altra tabella si carica con un avviso. Il formato dei salvataggi non cambia in E1.
- **Strumenti esterni:** GDAL, rasterio e QGIS restano opzionali per **ispezionare** i dati, non per generarli. Gli script dell'audit dimostrano che i formati necessari si leggono senza di loro.
- **Percorso alternativo, da decidere:** un passo Python offline con rasterio e shapely (licenze BSD [V]). È più rapido da scrivere ma aggiunge strumenti ai manutentori.

## 16. Dimensioni stimate

| Fonte | Originale | Necessario all'importazione | Note |
|---|---|---|---|
| ETOPO 2022 | 30″ globale 1,5 GB [V]; 15″ circa 5 GB [S]; 60″ 444 MB [V] | 30″ globale, 1,5 GB | — |
| Copernicus GLO-90 | globale 50–130 GB [S] | solo le tessere dei confini montani: 20 % dei collegamenti nell'estratto ha quota minima ≥ 500 m [M], quindi qualche centinaio di tessere da circa 5 MB [V-file], cioè **1–5 GB** [S] | — |
| WorldCover 2021 | 117 GB [V] | panoramica 1:64 letta per intervalli di byte: circa **2 GB** [S] | — |
| GRWL (statistiche) | 43,2 MB [V-file] | 43 MB | — |
| Köppen 2018 | 71 MB [V-file] | 23 MB (1 km, presente) | — |
| Köppen 2023 | 131 MB in TIF [V] | circa 30 MB [S] | — |
| ERA5-Land medie mensili 1991–2020 | circa 4–5 GB per variabile [S] | 4–6 variabili: **20–30 GB** [S], oppure una climatologia già calcolata se disponibile [NV] | — |
| ModE-RA | 133,29 GiB [V] | media d'ensemble di temperatura e precipitazione 1421–1821: circa 0,4 GB per variabile [S] | — |
| Natural Earth | già presente (7,3 MB fiumi) | — | — |

**Dati elaborati [S]:**
- **Per provincia:** quote 12 B, rilievo 4 B, terreno 4 B, superficie 4 B, clima 8 B, clima mensile 12 × 6 B, costa 2 B, stato dei campi 8 B. Sono circa **115 byte × 2.934 ≈ 340 KB**.
- **Per collegamento:** circa **24 byte × 7.103 ≈ 170 KB**.
- **Anomalie storiche facoltative:** 378 anni × 4 stagioni × 2 variabili × 1 byte sulle circa 5.000 celle ModE-RA di terra [S] fanno circa **15 MB**, oppure circa 9 MB se riportate alle province.

**Database distribuito:** circa **0,5 MB** senza anomalie storiche, 10–15 MB con. Per confronto, `world.aegeo` pesa 82 MB [M]. **Nessun raster globale va distribuito.**

## 17. Confronto finale

| Dataset | Copertura | Risoluzione | Licenza | Dimensioni | Utilità | Limiti | Esito |
|---|---|---|---|---|---|---|---|
| ETOPO 2022 | globale | 15″, 30″, 60″ | CC0 | 1,5 GB (30″) | quote, rilievo e classi per provincia | selle strette smussate a 30″ | **Consigliata** (già approvata) |
| Copernicus GLO-90 | globale | 3″ | Copernicus «F», con attribuzione | 1–5 GB in tessere | quota dei passi | superficie con vegetazione ed edifici, pochi metri | **Integrazione** (solo collegamenti montani) |
| Copernicus GLO-30 / EEA-10 | quasi globale / UE | 1″ / 10 m | F / ristretta | fino a circa 1 TB | nessuna oltre GLO-90 | tessere mancanti, accesso | Non necessaria |
| SRTM | 60° N–56° S | 1″ | CC0 | 100 GB | nessuna oltre ETOPO | non copre il Nord | Non necessaria |
| ASTER GDEM | 83° N–83° S | 1″ | libera | 388 GB | nessuna | artefatti | Non necessaria |
| FABDEM | 60° S–80° N | 1″ | non commerciale | — | già dentro ETOPO | licenza | **Non adatta** |
| ESA WorldCover | globale | 10 m | CC BY 4.0 | 117 GB (circa 2 GB utili) | roccia, ghiaccio, acqua, zone umide | moderno (2021); foreste e coltivi non storici | **Integrazione** (solo classi fisiche) |
| HydroRIVERS | globale | 15″ | contratto WWF | 544 MB | portate, gerarchia | **licenza**; nessuna navigabilità | **Non adatta** (rivalutare HydroSHEDS v2) |
| HydroBASINS | globale | 15″ | contratto WWF | — | bacini | licenza; ricavabile dalle quote | **Non adatta** |
| Natural Earth | globale | 1:10 milioni | pubblico dominio | presente | tracciati dei fiumi, coste, regioni (nomi) | nessuna dimensione dei fiumi; poligoni fisici imprecisi | **Consigliata** (già presente) |
| GRWL | fiumi ≥ circa 30 m | 30 m | CC BY 4.0 | 43 MB | larghezza dei grandi fiumi | abbinamento ai tracciati da fare con cura | **Consigliata** (nuova) |
| MERIT Hydro | globale | 3″ | NC oppure ODbL | — | area drenata | condivisione allo stesso modo | Non necessaria (alternativa a GRWL) |
| GMBA v2 | globale | poligoni | CC BY 4.0 | 252–322 MB | nomi e appartenenza delle catene | digitalizzato a mano | Integrazione facoltativa |
| Köppen-Geiger | globale | 1 km | CC BY 4.0 | 71 MB | zone climatiche per provincia | moderno (1980–2016) | **Consigliata** (già approvata; vedi D4 sulla versione 2023) |
| ERA5-Land | globale (terre) | 0,1°, mensile | CC BY | 20–30 GB in input | taratura stagionale: temperatura, precipitazione, neve, suolo | moderno; niente gelo diretto | **Consigliata per E3** |
| NOAA 20CRv3 | globale | 75 km, ogni 3 ore | pubblico dominio | — | solo 1806–1821, sperimentale | affidabilità bassa | Non necessaria |
| ACRE | — | — | nessuna | — | indiretta | non è un dataset | Non necessaria |
| ModE-RA | globale | 1,8°, mensile | CC BY 4.0 | 133 GiB (circa 1 GB utile) | anomalie stagionali 1444–1821 | grossolana; emisfero sud vuoto prima del 1800 | **Integrazione facoltativa** (fase dedicata) |
| OpenStreetMap | globale | — | ODbL | — | posizione di passi, guadi, ponti | moderna; condivisione allo stesso modo | **Non adatta** per i dati distribuiti |

## 18. Dataset consigliati

**Base, nessuna fonte nuova oltre a quelle approvate:**
- ETOPO 2022 a 30″, per quote, rilievo e classi delle province;
- Köppen-Geiger, per le zone climatiche;
- Natural Earth, già presente, per i tracciati dei fiumi.

**Integrazioni:**
- **GRWL:** larghezze dei fiumi.
- **Copernicus GLO-90:** solo sui confini montani.
- **WorldCover:** solo classi fisiche.
- **ERA5-Land:** medie mensili 1991–2020, per la taratura stagionale di E3.

**Facoltativa:**
- ModE-RA, per le anomalie storiche, in una fase separata dopo E3.

Totale da scaricare all'importazione: circa **26–40 GB** [S], quasi tutti ERA5-Land. Il gioco ne distribuisce **meno di 1 MB**.

## 19. Dataset esclusi

- **HydroRIVERS e HydroBASINS:** licenza.
- **FABDEM:** non commerciale.
- **SRTM, ASTER, GLO-30, EEA-10:** ridondanti.
- **OpenStreetMap:** ODbL e rete moderna. Se servono passi o guadi storici, vanno documentati a mano da fonti storiche, sotto 100 elementi e con fonti proprie, in una tabella separata.
- **Euro-Climhist:** licenza.
- **WorldClim:** licenza non chiara, già in P1.4.1.
- **LUH2, Luterbacher, Pauling, OWDA:** licenza non verificata; da riconsiderare solo dopo una conferma scritta.
- **EKF400:** superato da ModE-RA.
- **20CRv3, ACRE:** copertura o forma inadatte.

## 20. Rischi tecnici e scientifici

1. **Moderno spacciato per storico.** È il rischio principale. Ogni campo da fonti moderne (Köppen, ERA5-Land, WorldCover) va marcato come tale nei dati e nella documentazione del gioco.
2. **Licenze annidate.** ETOPO (CC0) contiene FABDEM (non commerciale); va registrato. Per HydroSHEDS v2 la licenza va riletta all'uscita.
3. **Province estese:** una classe media è falsa per un terzo delle province (§8). Le regole di movimento devono usare i collegamenti.
4. **Passi:** il minimo sul confine può essere una gola non percorribile. Con soli 30″ le selle risultano troppo alte. Serve GLO-90 e un controllo a campione con i valichi noti (Brennero, Monginevro, San Gottardo…).
5. **Determinismo:** il calcolo deve dare gli stessi interi su ogni macchina. Le statistiche si calcolano all'importazione (virgola mobile ammessa lì) e si distribuiscono come interi. Il gioco non ricalcola.
6. **Copertura non uniforme:** ModE-RA e le ricostruzioni sono dense in Europa e povere altrove. L'anomalia storica va data come «mancante», non estrapolata.
7. **Peso dell'importazione:** ERA5-Land è il grosso (20–30 GB). Si scarica una volta e si conservano solo le medie.
8. **Validità europea:** tutte le misure di questo audit sono sull'estratto europeo. La classificazione va riverificata globalmente in E2 su un campione per continente (Himalaya, Ande, Altopiano etiopico, deserti).

## 21. Roadmap E2–E8 (rivista)

Suddivisione proposta. Rispetto al brief anticipo la validazione e separo il clima storico.

- **E2 — Base geografica** (nessuna meccanica):
  - lettura GeoTIFF nell'importatore;
  - ETOPO: quote, rilievo e classi per provincia;
  - collegamenti: quota del confine, con GLO-90 sui confini montani;
  - fiumi: Natural Earth più GRWL;
  - WorldCover: classi fisiche;
  - tabella `environment.aeenv` con rapporto e test di riproducibilità;
  - **verifica globale della classificazione** e controllo dei valichi noti.
- **E3 — Clima stagionale:**
  - Köppen e ERA5-Land per le climatologie mensili;
  - funzioni deterministiche di temperatura, neve, gelo e fango, legate a latitudine, quota (dalla tabella) e distanza dal mare;
  - nessuno stato nel salvataggio.
- **E3b — Anomalie storiche** (facoltativa): ModE-RA, anomalie stagionali per anno, dichiarate dove mancano.
- **E4 — Movimento ambientale:** fattori ≥ 1 sul tratto (`leg_days`). I passi innevati rallentano ma non si chiudono.
- **E5 — Fatica:** marcia continuata contro riposo, senza effetto sulla forza in battaglia.
- **E6 — Perdite climatiche:** separate dal logoramento per rifornimenti.
- **E7 — Preparazione e IA:** acquisti con l'economia esistente, quartieri d'inverno, rinvio delle campagne. IA delle battaglie invariata.
- **E8 — Bilanciamento:** simulazioni a 10, 50 e 100 anni, determinismo, salvataggio e caricamento.

## 22. Decisioni ancora necessarie

| # | Decisione | Raccomandazione |
|---|---|---|
| D1 | Aggiungere **Copernicus GLO-90** solo per la quota dei passi sui collegamenti montani (attribuzione 6(b)/6(c)) | sì |
| D2 | **HydroRIVERS escluso**; dimensione dei fiumi da **GRWL** (CC BY 4.0). In alternativa MERIT Hydro sotto ODbL, oppure attendere HydroSHEDS v2 | GRWL |
| D3 | **WorldCover** solo per neve e ghiaccio, roccia, acqua e zone umide (come minimi). Foreste: (a) nessuna finché manca una fonte storica verificata, oppure (b) una «foresta potenziale» dichiarata stimata | WorldCover sì; foreste (a) |
| D4 | **Köppen:** restare al 2018 (approvato), oppure passare al **2023 v2**, con la mappa 1991–2020 come base e la 1901–1930 come riferimento | 2023 v2, base 1991–2020; motivazione: versione corretta, coerente con ERA5-Land 1991–2020 |
| D5 | **ERA5-Land**, medie mensili 1991–2020 (circa 20–30 GB da scaricare, una volta sola) per tarare E3 | sì |
| D6 | **Clima storico:** solo climatologia moderna dichiarata, oppure anche anomalie ModE-RA in una fase E3b | E3b separata, dopo E3 |
| D7 | **OSM** escluso dai dati distribuiti; eventuali passi e guadi storici documentati a mano | sì |
| D8 | **Pipeline:** C++ nell'importatore senza librerie nuove (raccomandato), oppure un passo Python offline con rasterio e shapely | C++ |
| D9 | **Classificazione del terreno:** quattro classi per cella (Kapos e soglia di Meybeck) come quote per provincia; catene come proprietà del collegamento | sì |
| D10 | **Province senza dati** (14 isolette senza cella Köppen, Antartide): cella più vicina marcata «derivato», oppure «mancante» con valori neutri | cella più vicina, marcata |
| D11 | **Licenze non chiare** (LUH2, Luterbacher, Pauling, OWDA): chiedere conferma scritta, oppure rinunciare | rinunciare per ora |
