# AETERNUM — E4.1: movimento degli eserciti e condizioni ambientali (4 novembre 2026)

Il movimento è la prima regola di gioco che legge geografia e clima. Fatica, perdite climatiche, preparazione invernale, effetti sugli assedi e sulle battaglie non esistono: appartengono a E4.2-E4.5 o restano esclusi.

**Convenzioni:** [M] misurato sui dati reali; [T] verificato da un test; [L] letto nel codice; [P] parametro provvisorio.

## 1. Il movimento prima di E4.1 [L]

| Parte | Dove | Come funzionava |
|---|---|---|
| Velocità | `refresh_speed`, `military.cpp` | il reggimento più lento: fanteria 20, cavalleria 30, artiglieria 15 km al giorno |
| Costo di un tratto | `MovementGraph::leg_days` | `⌈km ÷ velocità⌉`, almeno 1; nessun modificatore territoriale |
| Collegamenti | `from_world` | 2.934 province, 7.103 confini di terra; km sul cerchio massimo fra i punti etichetta |
| Percorsi | `find_path` (A*), `nearest` (Dijkstra) | Boost Graph; minimizzano i giorni |
| Marcia | `march` | contatore intero `days_marched`; arrivo a `leg_days`; il percorso è derivato e viene ricostruito dopo il caricamento |
| Calendario | `Simulation`, `date.hpp` | giorni seriali; prima avanza la data, poi i sistemi |
| Salvataggi | `save.cpp`, formato 19 | destinazione, prossima provincia, giorni marciati |
| Logistica | `within_reach`, mensile | la portata del rifornimento regionale è in giorni di marcia |
| IA | `ai.cpp` | legge giorni da `find_path` e `nearest` |
| Ritirate | `retreat_target` | sceglie il vicino anche con `leg_days` |

**Penalità già presenti:** nessuna. Non c'era nulla da non duplicare nel movimento. Il logoramento per mancanza di rifornimenti è separato e non è stato toccato.

**Due punti in cui lo stesso numero aveva due usi:** la portata dei rifornimenti e la scelta della ritirata usavano `leg_days`. Se avessero seguito il clima, sarebbero cambiate economia e battaglie. `leg_days` resta quindi il costo di base.

## 2. Architettura

| Elemento | Modifica |
|---|---|
| `sim/movement_environment.*` | nuovo; funzioni pure dei dati e della data, nessuno stato salvato |
| `MovementGraph` | `LegTimeModel` facoltativo, `leg_step`, `leg_days_from`, ricerche con data |
| `ArmyOrder::leg_progress` | nuovo; miliardesimi del tratto; `days_marched` resta |
| `march`, `days_to_arrival` | avanzano giorno per giorno quando c'è il modello |
| `plan_route`, `order_return`, `ai.cpp` | passano la data alle ricerche |
| `data/rules/military.json` | `movement.environment`; nessun file nuovo, `climate_model.json` non è duplicato |
| Salvataggio | formato 20; senza modello il campo resta zero e il checksum non cambia |
| `aeternum_sim movement`, `run --distance-only` | misura e confronto; non cambiano nulla |

Senza dati, o con `enabled: false`, il gioco avvisa e usa il movimento di prima.

## 3. Formule

```
giorni = base × min(geografia × altitudine × clima, 12) + attraversamento
base   = km ÷ velocità

geografia     = media dei due lati di: Σ peso(classe) × fattore(classe) × (1 + zone_umide × (2 − 1))
peso(classe)  = quota(classe) × preferenza(classe), normalizzato
altitudine    = [1 + salita/1000 × 8,33 / km + passaggio × 0,15 × max(0, quota − 1500)/1000] × (1,15 se c'è una catena), al massimo 4
passaggio     = min(0,5; 25 km / km), se c'è una catena o la quota è ≥ 1000 m; altrimenti 0
clima(mese)   = (1 − passaggio) × terreno(mese) + passaggio × valico(mese), al massimo 6
terreno(mese) = media dei due lati di: Σ peso(classe) × (1 + neve_c × copertura + prof_c × profondità + 0,1 × gelo + 0,5 × fango)
fango         = mud_potential × (1 + zone_umide × 0,5) × (1 − roccia_e_deserto × 0,5)
valico(mese)  = il peggiore dei due lati di: 1 + 1,5 × copertura + 0,5 × profondità + 0,1 × gelo, dalla fascia altimetrica della quota
attraversamento = giorni_fiume × (1 + 0,5 × piena) × (1 − 0,5 × ghiaccio)
piena         = limitata a 0-1: deflusso del mese ÷ media annua − 1, il maggiore delle due rive
ghiaccio      = 0 se la media del mese è ≥ 0; altrimenti rampa fra 30 e 60 cm di ghiaccio potenziale, il minore delle due rive
giorno d      = interpolazione lineare fra le metà dei due mesi attorno a d (clima e attraversamento)
```

**Avanzamento:** ogni giorno `leg_progress += ⌈10⁹ ÷ giorni(d)⌉`; arrivo a 10⁹. Con condizioni costanti un tratto dura esattamente `⌈giorni⌉`.

**Stessi dati, una sola componente:** quote di terreno e zone umide → geografia; quota del passaggio, salita, catena → altitudine; neve, gelo, fango → clima; fiumi → attraversamento. La zona umida rientra nel fango solo come peso sull'indice stagionale, con un parametro proprio.

## 4. Parametri

La classe è nel file delle regole; un valore senza classe viene rifiutato [T].

| Parametro | Valore | Classe |
|---|---|---|
| `climb_km_per_1000m` | 8,33 | letteratura: regola di Naismith, 1 ora per 5 km più 1 ora per 600 m. Letta su Wikipedia, fonte terziaria, e vale per escursionisti, non per eserciti |
| `terrain_factor` | 1 / 1,2 / 1,1 / 1,5 | gioco |
| `wetland_factor` | 2 | gioco |
| `snow_cover` | 0,3 / 0,45 / 0,45 / 0,8 | gioco |
| `mud` | 0,5 | gioco: `mud_potential` è esplorativo |
| `passage_snow_cover` | 1,5 | gioco |
| `river_classes` | 30 m: 0,5 giorni; 100 m: 1; 300 m: 2; 800 m: 3 | gioco |
| Tetti: `max_altitude_factor`, `max_climate_factor`, `max_total_factor` | 4 / 6 / 12 | gioco |
| `high_from_m` | 1.500 | gioco |
| Tutti gli altri (21 voci) | vedi `military.json` | provvisori |

**Nessun parametro è classificato come derivato da dati.** Dai dati vengono gli ingressi: km, quote, quote di terreno, larghezze GRWL, mesi CHELSA, anomalie ModE-RA. Nessun parametro è tarato su marce storiche.

I primi valori davano 4,3 volte la base a luglio sul Gran San Bernardo. Li ho abbassati dopo la misura sui dati reali, verso gli ordini di grandezza del progetto P1.4.1: è un bilanciamento, non una calibrazione.

## 5. Effetti sui dati reali [M]

Fanteria, 20 km al giorno, clima di riferimento.

| Collegamento | km | Geo | Alt | Clima gen / apr / lug | Fiume gen / lug | Giorni lug / gen |
|---|---:|---:|---:|---:|---:|---:|
| Gran San Bernardo (2.469 m) | 52 | 1,45 | 1,28 | 2,62 / 2,56 / 1,54 | 0,25 / 0,72 | 8 / 13 |
| San Gottardo (2.106 m) | 38 | 1,38 | 1,37 | 2,57 / 2,55 / 1,52 | 0,37 / 0,68 | 6 / 10 |
| Piccolo San Bernardo (2.188 m) | 83 | 1,38 | 1,29 | 2,36 / 2,26 / 1,06 | 0 | 8 / 18 |
| Somport (1.632 m) | 110 | 1,12 | 1,24 | 1,74 / 1,65 / 1,00 | 0 | 8 / 14 |
| Roncisvalle (1.057 m) | 69 | 1,11 | 1,00 | 1,40 / 1,20 / 1,00 | 0 | 4 / 6 |
| Le Perthus (283 m) | 23 | 1,13 | 1,00 | 1,29 / 1,18 / 1,00 | 0 | 2 / 2 |
| Pianura: Nenets - Komi | 145 | 1,20 | 1,00 | 1,60 / 1,56 / 1,05 | 0 | 10 / 14 |
| Pianura: Leningrado - Novgorod | 127 | 1,06 | 1,00 | 1,54 / 1,98 / 1,00 | 0,68 / 1,26 | 8 / 12 |
| Lena: Sacha - Irkutsk | 1.737 | 1,12 | 1,00 | 1,60 / 1,61 / 1,02 | 1,75 / 5,25 | 115 / 158 |
| Brahmaputra: Rangpur - Meghalaya | 244 | 1,07 | 1,00 | 1,00 / 1,18 / 1,46 | 3,25 / 4,88 | 24 / 17 |

- **Deviazione reale:** Nizza → Torino va diretta a luglio (10 giorni) e passa da Ponente a gennaio (17 giorni).
- **Primavera:** sulle pianure del Nord-Est aprile può costare più di gennaio, per il disgelo e il fango. Nessuna regola nomina un Paese.
- **Monsoni:** il Brahmaputra costa più a luglio che a gennaio.

| Mese | Totale ÷ base: mediana, 90°, 99°, massimo | Solo clima: mediana, 90°, 99°, massimo |
|---|---|---|
| gennaio | 1,36 / 1,99 / 3,58 / 5,40 | 1,13 / 1,58 / 2,21 / 2,62 |
| aprile | 1,26 / 2,01 / 3,64 / 5,25 | 1,03 / 1,68 / 2,25 / 2,56 |
| luglio | 1,22 / 1,69 / 2,29 / 4,45 | 1,00 / 1,44 / 1,53 / 2,44 |
| ottobre | 1,26 / 1,69 / 2,19 / 4,21 | 1,01 / 1,44 / 1,52 / 2,31 |

Il tetto di 12 non viene mai raggiunto in questi mesi: il massimo è 5,40. Nessun collegamento è chiuso.

**Constrained:** i collegamenti con un'anomalia nel valore del giorno sono lo 0 % nel gennaio 1444, il 12,7 % nel luglio 1444, il 33,1 % nel gennaio 1800, il 78,4 % nel gennaio 1900.

## 6. Campagna reale, 5 anni dal 1444 [M]

`world_1444`, seme 1444, con tutte le IA.

| | Con ambiente | Sola distanza |
|---|---:|---:|
| Battaglie | 75 | 82 |
| Province occupate alla fine | 35 | 28 |
| Reggimenti | 213 | 200 |
| Spesa mensile per eserciti | 118,5 | 112,4 |
| Tempo per giorno simulato | 4,9-5,8 ms | 5,0 ms |
| Checksum | `8a6c57e1baf3e19a` | `4b79cfb8bfdf86b8` |

- **Determinismo:** due esecuzioni identiche danno lo stesso checksum; un salvataggio e ricaricamento al giorno 400 non lo cambia.
- **Invarianti:** 59 mesi controllati, 0 violazioni.
- **Effetti indiretti:** battaglie, occupazioni e spese cambiano perché gli eserciti arrivano altrove e in altri tempi. Nessuna regola di battaglia o di economia legge l'ambiente [T], ma le partite prendono un'altra strada. Il confronto copre un solo seme: non è una misura di bilanciamento.

## 7. Test

28 test nuovi in `tests/test_movement_environment.cpp`: 22 sintetici, 6 `Real*` sui dati importati. Coprono i 13 casi obbligatori e le verifiche richieste: nessuna teletrasportazione, nessuna duplicazione, nessun blocco, battaglie ed economia invariate con eserciti fermi, nessun doppio conteggio, A* uguale a Dijkstra.

| Suite | Passati | Falliti | Saltati | Totale |
|---|---:|---:|---:|---:|
| ci | 922 | 0 | 0 | 922 |
| release | 922 | 0 | 0 | 922 |
| release senza il campione GRIB | 921 | 0 | 1 | 922 |

**Problemi trovati dai test:** `astar_search` di Boost sottostimava fino a 26 giorni con pesi dipendenti dalla data, perché su grafi non orientati rilassa un arco nei due sensi con lo stesso peso. Le ricerche con data usano ora una ricerca esplicita. Il ghiaccio, con soglia 15 cm, gelava un fiume dopo un solo mese a −1,5 °C; la soglia è ora 30 cm.

## 8. Limiti

- **Tutti i parametri sono da bilanciare**; nessuno è confrontato con marce storiche.
- **Permeabilità non misurata:** i dati non hanno tipo di suolo né drenaggio. Il bucket del suolo ha una sola capacità, quindi distingue i climi, non i terreni. La quota di roccia e deserto è solo un'approssimazione.
- **Strade, ponti, guadi e foreste non esistono nei dati.** Una valle con una strada romana costa come una senza.
- **Passi alti a luglio:** San Gottardo e Gran San Bernardo hanno un fattore climatico di circa 1,5, perché il modello conserva neve nella fascia dei 2.000 m fino a metà luglio. Sembra alto.
- **Quote dei passi:** 4 passi sostituiscono la stima automatica; per gli altri 11 vale la quota più bassa stimata del confine. Sopra la fascia più alta della provincia vale quella fascia, senza estrapolare.
- **Province grandi:** su un collegamento di 1.700 km un solo mese di partenza incide per mesi, e tratti molto brevi restano a un giorno anche d'inverno.
- **Anomalie:** il modello ripete l'anomalia dell'anno nel suo ciclo di riscaldamento, quindi neve e suolo risentono meno degli anni precedenti reali.
- **Ghiaccio fluviale:** il coefficiente viene da un solo lago e un fiume scorre; l'effetto è esplorativo.
- **Memoria:** `climate_history.aehist` è letto per intero, circa 166 MB in più e circa 0,3 s all'avvio.
- **Ricerche:** con la data costano circa 10 volte di più (0,28 ms contro 0,03 ms), senza effetto misurabile sul tempo di una campagna.
- **Determinismo fra macchine:** i valori mensili nascono da calcoli in virgola mobile, poi arrotondati. È verificato sulla stessa build, non fra compilatori o sistemi diversi.
- **Non verificato nel gioco grafico:** il disegno della posizione di un esercito in marcia (`miniature_ui.cpp`) è compilato ma non eseguito.
