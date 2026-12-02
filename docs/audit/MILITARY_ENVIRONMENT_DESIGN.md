# AETERNUM — P1.4.1: ambiente, stagioni e movimento militare (progetto, 2 novembre 2026)

Fase di **audit e progettazione**: nessun codice del gioco è stato modificato. L'unico calcolo eseguito è una verifica di fattibilità fuori dal gioco (§2.3), con uno script nella cartella temporanea della sessione, che legge i dati già presenti.

- **Convenzioni:**
  - «osservato» = letto nel codice o misurato;
  - «dedotto» = ricavato;
  - «proposta» = da decidere;
  - i numeri dei parametri sono **scelte di progetto provvisorie, non dati storici**, salvo dove è citata una fonte.
- **Da preservare:**
  - fortificazioni e assedi di P1.3.2;
  - battaglie campali, IA delle battaglie;
  - economia e tasse;
  - determinismo;
  - formato dei salvataggi (in questa fase).

## 1. Stato attuale dei sistemi (osservato nel codice)

| Sistema | Dove | Come funziona oggi | Punto d'aggancio |
|---|---|---|---|
| Rete terrestre | `sim/movement_graph.*` | 2.934 province, 7.103 collegamenti; peso = km sul cerchio massimo fra i punti etichetta | il costo di un tratto è calcolato in **un solo punto**, `leg_days` |
| Tempo di un tratto | `MovementGraph::leg_days` | `ceil(km ÷ km al giorno)`, almeno 1; velocità = la più lenta dei reggimenti (fanteria 20, cavalleria 30, artiglieria 15 km al giorno) | qui entrano terreno e stagione |
| Percorsi | `find_path` (A*), `nearest` (Dijkstra) | A* stima con km in linea d'aria ÷ velocità: è ammissibile perché ogni tratto costa almeno la sua distanza | **i fattori ambientali devono essere ≥ 1**, altrimenti A* non è più esatto |
| Marcia giornaliera | `military.cpp`, `march` | `days_marched` cresce di 1 al giorno; arriva quando raggiunge `leg_days` | il progresso dovrà dipendere dalle condizioni del giorno |
| Morale | `military.cpp` (mensile) | recupera il 25 % al mese fuori battaglia; le battaglie lo consumano | la fatica potrà rallentare il recupero |
| Rifornimenti e logoramento | `requisition_and_supply` (mensile) | perdita = 5 % × quota mancante dei rifornimenti; regionale P1.2.7 | il logoramento climatico va **separato** da questo |
| Riposo dell'IA | `ai.cpp`, `rested` | un esercito marcia contro il nemico con almeno il 50 % del morale (`march_morale`) | la fatica entrerà qui |
| Rientro forzato, IA delle capitali e del campo aperto | P1.2.3–P1.2.9 | usano `find_path`/`nearest` e i giorni | ereditano i tempi nuovi senza modifiche |
| Assedi | P1.3.2 | non toccati | gli assedianti sono eserciti: il logoramento climatico li toccherebbe (§8, decisione D2) |
| Economia | `goods.cpp` | unica regola geografica: il grano per fasce di latitudine (oltre 62° non si coltiva); nessuna stagione | **non toccata** |
| Salvataggi | formato 19 | campi facoltativi; checksum che include un campo solo se diverso da zero | lo stesso schema per fatica e progresso del tratto (§9) |

La documentazione lo prevedeva già (`docs/military.md`, «Rete terrestre»): «Mancano nei dati e quindi non sono inventati: terreno, fiumi da guadare, strade, fortezze. I giorni per collegamento si calcolano in un solo punto (`leg_days`): terreno e altri modificatori potranno entrarvi».

## 2. Dati geografici

### 2.1 Già disponibili (osservato)

| Dato | Dove | Stato | Uso per l'ambiente |
|---|---|---|---|
| Latitudine e longitudine | `ProvinceRecord::seed`, `label_point` | per ogni provincia | stagioni e emisfero; base del clima |
| Superficie | `area_km2` | sì | densità; ripari |
| Collegamenti e distanze | grafo, 7.103 collegamenti | sì | i tratti su cui applicare i fattori |
| Costa | `ProvinceRecord::sea_zones`, `coastal` dell'economia | sì | mitezza marittima |
| Fiumi | Natural Earth 10m e 50m, livello `rivers` | solo disegno | **ricavabile**: attraversamenti di grandi fiumi per collegamento (intersezione tratto–fiume) |
| Regioni fisiche | `ne_10m_geography_regions_polys`, livello `relief` | solo disegno ed etichette; 1.047 poligoni: 222 catene, 58 deserti, 72 altipiani, 30 pianure, 4 tundre, 3 zone umide | approssimativo (§2.3) |
| Rilievo ombreggiato | SR_50M (da quote SRTM Plus) | un'immagine di ombreggiatura: il gioco «non legge quote come numeri» (`raster.hpp`) | non è una quota |
| Colori Natural Earth II | NE2_50M_SR | tinte di vegetazione e terre aride | solo un indizio, non una classe |
| Distanza dalla costa | `coast_distance` (`raster.cpp`) | solo per l'acqua (fascia costiera) | **ricavabile** per la terra con la stessa funzione: continentalità |
| Mercati e rifornimenti | `goods.cpp`, P1.2.7 | sì | invariati; li usa la preparazione futura |
| Sviluppo | economia | sì | ripari e quartieri d'inverno (proposta) |

### 2.2 Mancanti
- **Quote numeriche** (media, massima, rugosità) per provincia, e quota del passaggio fra due province.
- **Foreste e paludi:** Natural Earth ha solo 3 zone umide; nessuno strato di foreste.
- **Clima:** temperature, precipitazioni, neve. Il progetto non ha nessun dato climatico.
- **Strade, ponti, guadi, passi:** nessun dato.
- **Clima storico 1444–1821:** la Piccola era glaciale non è documentata nel progetto.

### 2.3 Verifica di fattibilità (osservato)

Le quote ETOPO 2022 30″ del prototipo Godot (`prototype/godot4-render/.data/raw`, estratti per −10…30° E, 34…56° N, fuori dal repository) coprono **543 province**. Per ognuna ho calcolato media, 90° percentile e deviazione delle quote su una griglia di 0,05°, e la confronto con l'appartenenza ai poligoni «Range/mtn» di Natural Earth (almeno il 30 % dei punti dentro).

| Classe dalle quote | dentro le catene NE | fuori |
|---|---:|---:|
| montagna (p90 ≥ 1.500 m o media ≥ 900 m) | 42 | **24** |
| collina (p90 ≥ 600 m o deviazione ≥ 200 m) | 116 | 95 |
| pianura | **39** | 227 |

- **Montagne mancate dai poligoni:** altipiani balcanici (Kjustendil, Smoljan, Mavrovo, Ocrida…) e la Meseta castigliana (Soria, Ávila, Teruel…: oltre 900 m di media, ma è un **altopiano**, non una montagna).
- **Pianure dentro i poligoni:** coste algerine dentro l'Atlante, colline bulgare dentro i Balcani, la Vallonia.
- **Esempi ben classificati:** Tirolo (media 1.732 m, p90 2.604), Vallese (2.096 / 3.058), Grigioni (2.009 / 2.690); Baviera 512 m di media ma massimo 2.470 (provincia grande ed eterogenea).

**Conclusioni:**
1. I poligoni di Natural Earth da soli non bastano: sbagliano in entrambe le direzioni.
2. Servono le quote, e più della media serve la **rugosità** (deviazione, p90 − media), per distinguere un altopiano da una montagna.
3. Le province sono grandi (unità amministrative moderne): conta la quota del **passaggio** fra due province, non solo la media.

### 2.4 Fonti candidate (da autorizzare: dati nuovi, non librerie)

| Fonte | Che cosa dà | Licenza (verificata) | Dimensione | Nota |
|---|---|---|---|---|
| **ETOPO 2022** (NOAA NCEI), estratto ERDDAP a 2′ o 5′ globale | quote | «The data may be used and redistributed for free», nessuna garanzia (attributo `license` del dataset, già registrato in `ASSETS_LICENSES.md` per il prototipo) | a 5′ circa 9 milioni di celle (dedotto); a 2′ circa 58 milioni | già usata nel prototipo con SHA-256; serve solo all'importazione, il gioco legge la tabella derivata |
| **Köppen-Geiger 1 km** (Beck et al. 2018, *Scientific Data* 5:180214) | classe climatica | **CC BY 4.0** (campo `license` del record figshare 6396959) | `Beck_KG_V1.zip`, 70.961.149 byte | descrive il clima **1980–2016**: va dichiarato come clima moderno di riferimento, non storico |
| WorldClim | temperature e precipitazioni mensili | la pagina dice solo «for use in research and related activities»: licenza non chiara | — | **esclusa** finché la licenza non è chiara |
| Foreste (copertura del suolo) | foresta, palude | nessuna fonte verificata in questa fase | — | per ora: zone umide di Natural Earth, deserti e tundra dai poligoni, e la classe Köppen |

Senza autorizzazione per i dati nuovi c'è un **livello A ridotto**:
- latitudine;
- continentalità dalla distanza dalla costa;
- poligoni fisici per le montagne;
- tutto deterministico, ma con gli errori misurati al §2.3.

Il **livello B** (ETOPO + Köppen) è la raccomandazione.

## 3. Architettura proposta

```
dati di importazione (ETOPO, Köppen, Natural Earth) ──► aeternum_import environment
        └─► data/world/environment/provinces.json   (tabella statica, versionata, con gli SHA-256 delle fonti)
                 per provincia: quota media/p90, rugosità, classe di terreno, zona climatica, continentalità
                 per collegamento: quota massima del passaggio, grandi fiumi attraversati
data/rules/environment.json  ──► sim::EnvironmentRules (parametri: §5)
sim/environment.{hpp,cpp}    ──► funzioni pure e deterministiche:
        conditions(province, giorno)  → temperatura, neve, fango, gelo, caldo, estremo
        leg_factor(collegamento, giorno, unità) → moltiplicatore ≥ 1 dei giorni
        exposure(esercito, giorno)     → esposizione climatica
sim/military.cpp: march (progresso del tratto), fatica, logoramento climatico (mensile, separato dal rifornimento)
sim/ai.cpp (fase successiva): rischio di una campagna, svernare, rinviare
```

**Scelte:**
- **Una tabella statica per provincia e una per collegamento**, generate all'importazione e mai nel gioco. Il gioco non legge raster, non cresce di dipendenze e resta veloce.
- **Il clima è una funzione del giorno, senza stato:** nessun dato climatico nel salvataggio. Lo stesso giorno dà le stesse condizioni, da qualunque punto si carichi.
- **Interi:** decimi di grado, millesimi; nessun numero in virgola mobile nella simulazione nuova. I valori mensili per provincia sono precalcolati come interi (12 × 2.934 righe), così macchine diverse danno lo stesso risultato.
- **`environment.json` separato da `military.json`:** il clima servirà anche ad altro (agricoltura, navigazione), ma qui lo usa solo il militare. Le soglie militari (fatica, logoramento) stanno in `military.json` → `environment`.
- **Impronta dei dati:** la tabella ha un'impronta (SHA-256) registrata nel salvataggio, come quella della mappa. Un salvataggio con un'altra tabella si carica con un avviso.

## 4. Formule proposte

### 4.1 Clima (per provincia, deterministico)

Ogni zona climatica z (dalla classe Köppen del livello B, o dalle regole del livello A) ha nella configurazione:
- temperatura media annua di base T̄_z,
- escursione A_z (dal mese più freddo al più caldo),
- regime delle precipitazioni (12 pesi mensili),
- quota della neve.

Per la provincia p al giorno d:

```
T(p,d) = T̄_z + λ·(φ_p − φ_z) + γ·h_p + A_p/2 · cos(2π·(d − d_max)/365)   [decimi di °C, interi]
  λ    : variazione con la latitudine dentro la zona (negativa verso i poli)
  γ    = −0,65 °C ogni 100 m (gradiente termico standard dell'atmosfera)
  A_p  = A_z · (1 + κ·continentalità_p)        (escursione più ampia lontano dal mare)
  d_max= giorno del picco: ~200 (metà luglio) a nord dell'equatore, ~17 a sud
P(p,d) = peso mensile del regime della zona     (secco / umido)
```

Condizioni derivate, tutte soglie configurabili:

| Condizione | Quando |
|---|---|
| gelo | T ≤ −2 °C (terreno e fiumi ghiacciati da T ≤ −8 per i fiumi) |
| neve | T ≤ 0 °C in un mese umido, oppure quota del passaggio sopra la linea della neve della zona e della stagione |
| fango | disgelo (T fra −2 e +6 dopo un mese di gelo: la *rasputitsa* nasce da qui) oppure mese molto piovoso, su pianura, foresta o palude |
| caldo | T ≥ 28 °C; **estremo** con T ≥ 33 in zona arida |
| freddo estremo | T ≤ −15 °C |

Le zone richieste sono **mediterranea** (Köppen Cs), **temperata** (Cf/Cb), **continentale** (Df/Dw caldi), **fredda** (Dfc/Dfd/ET) e **montana** (rugosità alta o quota oltre la soglia: prevale sulla zona). Si aggiungono arida (B) e tropicale (A), che il mondo del 1444 contiene.

- **Nessun calendario unico:** un inverno a Lisbona, a Mosca e sul Brennero sono tre condizioni diverse nello stesso giorno.
- **Anomalie annue** (facoltative, spente per difetto): uno scostamento ±σ per anno e zona, da un hash di (seme della campagna, anno, zona). Deterministico, mai dal generatore casuale degli eserciti.
- **Anni storici documentati** (per esempio il 1709 o il 1816 «senza estate»): solo come dati con fonte, in una fase futura. Nessuno è inventato qui.
- **Piccola era glaciale:** un parametro `historical_offset` (per difetto 0), dichiarato come scelta di progetto. Il clima di riferimento è quello del 1980–2016 (Köppen).

*Superato per il clima da E3.3 (`MILITARY_ENVIRONMENT_CLIMATE.md`, §12): le zone Köppen con mesi inventati, il gradiente fisso di −0,65 °C ogni 100 m e l'`historical_offset` uniforme non vanno realizzati. I dati reali contengono già la quota, e un gradiente aggiunto la conterebbe due volte. Le regole sul movimento di questo documento restano una proposta da autorizzare.*

### 4.2 Movimento (fase 2 del brief)

Giorni di un tratto fra le province a e b, per un'unità u, il giorno d:

```
giorni = ceil( km(a,b) ÷ km_al_giorno(u) × T(a,b) × S(a,b,d,u) × F(esercito) ) + fiumi(a,b,d)
  T  terreno, statico (il più difficile dei due estremi, più la quota del passaggio)  ≥ 1
  S  stagione e tempo del giorno, ≥ 1
  F  fatica (§4.3), ≥ 1
```

| Terreno o condizione | T o S proposto | Esempio |
|---|---|---|
| pianura | 1,0 | Lombardia in estate: invariato |
| collina | 1,25 | |
| foresta fitta | 1,3 | |
| palude | 1,5; con il gelo 1,1 (si cammina sul ghiaccio) | Pripjat in gennaio |
| montagna | 1,75 | |
| passo alto (passaggio oltre 1.800 m) | 2,0 | Alpi in estate |
| fango | × 1,5 su pianura, foresta e palude; artiglieria × 1,3 in più | *rasputitsa* di primavera |
| neve in pianura | × 1,3; la cavalleria perde il vantaggio (si muove come la fanteria) | |
| passo innevato | × 2,5, quindi 2,0 × 2,5 = 5 volte il tempo di pianura. **Non chiuso**: si passa, ma piano e con perdite (§4.4) | Gran San Bernardo in maggio |
| terreno ghiacciato | toglie la penalità di palude e fiume; nessun effetto in montagna | |
| grandi fiumi | +1 giorno per fiume attraversato; 0 se gelato | |

**Coerenza con A*:**
- ogni fattore è ≥ 1, quindi il tempo di un tratto non scende mai sotto `km ÷ velocità` e A* resta esatto;
- il costo di un percorso si calcola con le condizioni del giorno della pianificazione;
- la marcia ricalcola ogni giorno il progresso del tratto con le condizioni del giorno (§9).

**Effetto sull'IA** (dedotto):
- `nearest` e `find_path` misurano già in giorni: un passo innevato in inverno diventa lontano e l'IA lo evita da sola;
- `war_reach_days` (90) e i 30–45 giorni di intervento e di riunione si accorciano di fatto in inverno e in montagna;
- l'IA delle capitali e quella del campo aperto non vanno toccate, perché leggono i giorni.

### 4.3 Fatica e riposo (fase 3 del brief)

La fatica è un numero per esercito, 0–1.000.

| Giorno | Variazione |
|---|---|
| di marcia | + 5 × T × S (circa 5 in pianura d'estate, circa 25 su un passo innevato) |
| marcia forzata (ordine futuro: velocità × 1,5) | il doppio |
| di battaglia | + 30 |
| d'assedio | + 2 (lavori, turni) |
| di riposo (fermo, fuori battaglia) | − 20 in terra propria o amica; − 10 altrove; − 5 senza riparo con il freddo estremo |

**Effetti:** nessuno sotto 300 (circa due mesi di marcia in pianura, o dieci giorni su passi innevati), poi crescenti in modo lineare fino a 1.000:
- **velocità:** F = 1 + 0,25 × max(0, fatica − 300) ÷ 700, quindi al più del 25 % più lenta;
- **recupero del morale:** 25 % al mese × (1 − 0,5 × max(0, fatica − 300) ÷ 700);
- **esposizione climatica:** × (1 + 0,5 × la stessa quota) (§4.4);
- **riposo dell'IA:** un esercito non è «riposato» con la fatica oltre 500 (oltre al morale).

**Capacità di combattimento:** sarebbe la conseguenza naturale (per esempio −10 % di potenza a fatica piena), ma **cambia la regola delle battaglie campali**, che il brief vieta. Resta fuori dalla prima implementazione (decisione D3).

**Recupero dopo una battaglia:** la fatica e il morale già esistente; nessuna regola nuova.

Un esercito che ha marciato qualche giorno non è toccato: la soglia di 300 chiede settimane di marcia continua o condizioni dure.

### 4.4 Sopravvivenza e logoramento climatico (fase 4 del brief)

È **separato** dal logoramento per i rifornimenti, nel report e nel registro. È calcolato ogni giorno sull'esercito, e applicato alla chiusura del mese come quello attuale.

```
perdita giornaliera (millesimi degli uomini) =
      freddo:  k_f × max(0, −5 − T)      [per grado sotto −5 °C]
    + caldo:   k_c × max(0, T − 30)       [solo in zona arida o in estate senza acqua: fiume o costa la tolgono]
    + malattia:k_m × M(zona, mese, palude, accampamento grande, assedio)
  × riparo     (in provincia propria o amica con sviluppo: quartieri d'inverno 0,3; accampamento 1; marcia 1,2)
  × preparazione (§5; per difetto 1, ancora nessuna preparazione)
  × fatica     (1 … 1,5)
  × animali    (cavalleria × 1,5 per freddo e foraggio)
perdita del mese = al più max_monthly_loss (20 %) insieme al logoramento per i rifornimenti
```

Valori proposti: `k_f` = 0,08 ‰ al giorno per grado e `k_c` = 0,05 ‰. La malattia vale da 0 a 0,5 ‰ al giorno: estate calda e umida, paludi, eserciti oltre 20.000 uomini o fermi più di un mese.

**Ordini di grandezza** (dedotti dalla formula, da verificare con le simulazioni):

| Situazione | Perdita al mese |
|---|---:|
| Esercito impreparato in marcia a −25 °C, stanco, cavalleria | circa 0,08 × 20 × 30 × 1,2 × 1,5 ≈ **8,6 %** (fanteria), 13 % (cavalleria) |
| Con i rifornimenti a zero in terra nemica (+5 % oggi) | circa 13–18 % al mese, cioè **un terzo dell'esercito in due mesi** senza combattere: devastante, non inevitabile |
| Lo stesso esercito in quartieri d'inverno in terra propria | 0,08 × 20 × 30 × 0,3 ≈ **1,4 %** |
| Esercito preparato in quartieri d'inverno (preparazione 0,5) | circa 0,7 % |
| Estate mediterranea, esercito fermo all'assedio | solo malattia, circa 0,5–1,5 % |
| Pianura temperata in ottobre | 0 |

- **Nessuna penalità per regione:** non esiste un «modificatore Russia». Le perdite vengono da temperatura, riparo, rifornimenti e fatica. Le pianure russe in gennaio sono a −10…−20 °C per il clima della zona (Köppen Dfb/Dfc), non per un'etichetta.
- **Tetto mensile:** il 20 %, che impedisce la distruzione automatica. Una distruzione può venire solo dalla somma di molti mesi di scelte sbagliate.

## 5. Parametri configurabili (proposta)

`data/rules/environment.json`:

```json
{
  "climate_zones": {
    "mediterranean": { "annual_mean": 16.0, "range": 15.0, "rain": [9,8,7,6,4,2,1,2,4,7,9,10], "snowline_m": 1600 },
    "temperate":     { "annual_mean": 10.0, "range": 15.0, "rain": [8,7,7,7,8,8,8,8,8,9,9,9], "snowline_m": 1200 },
    "continental":   { "annual_mean":  5.0, "range": 28.0, "rain": [5,4,5,7,9,11,11,10,8,7,6,6], "snowline_m": 800 },
    "cold":          { "annual_mean": -2.0, "range": 32.0, "rain": [5,4,5,6,8,10,11,11,9,8,6,5], "snowline_m": 400 },
    "mountain":      { "annual_mean":  4.0, "range": 18.0, "rain": [8,8,9,9,10,10,9,9,8,8,8,8], "snowline_m": 0 },
    "arid":          { "annual_mean": 22.0, "range": 18.0, "rain": [2,2,2,1,1,0,0,0,0,1,2,2], "snowline_m": 3000 },
    "tropical":      { "annual_mean": 26.0, "range": 4.0,  "rain": [6,6,7,9,11,12,12,12,11,9,7,6], "snowline_m": 4500 }
  },
  "lapse_per_100m": -0.65,
  "continentality": 0.5,
  "historical_offset": 0.0,
  "annual_anomaly": { "enabled": false, "sigma": 1.0 },
  "conditions": { "frost": -2.0, "river_ice": -8.0, "snow": 0.0, "thaw": [-2.0, 6.0], "heat": 28.0, "extreme_heat": 33.0, "extreme_cold": -15.0 }
}
```

`data/rules/military.json` → `environment` (nuova sezione):
- terreno: pianura 1,0, collina 1,25, foresta 1,3, palude 1,5, montagna 1,75, passo alto 2,0, soglia del passo alto 1.800 m;
- stagione: fango 1,5, neve 1,3, passo innevato 2,5, palude gelata 1,1, giorni per fiume 1;
- fatica: per giorno di marcia 5, battaglia 30, assedio 2; riposo −20 / −10 / −5; soglia 300; velocità al più 0,25; morale al più 0,5;
- sopravvivenza: freddo 0,08, caldo 0,05, malattia al più 0,5 (‰ al giorno); ripari 0,3 / 1 / 1,2; cavalleria 1,5; tetto mensile 0,2.

Controlli al caricamento, come per le fortificazioni: fattori ≥ 1, soglie ordinate, quote in [0, 1].

## 6. Effetti previsti sul gameplay (dedotti)
- **Campagne stagionali:**
  - le guerre di montagna rallentano d'inverno;
  - le pianure dell'Est diventano lente in primavera (fango) e pericolose in inverno (freddo), comode in estate e su terreno gelato;
  - il Mediterraneo resta praticabile d'inverno.
- **Le Alpi in estate** costano circa il doppio di una pianura; **d'inverno** circa cinque volte, più il freddo: si passa, ma si paga.
- **Quartieri d'inverno:** fermarsi in terra propria dimezza la fatica e quasi annulla il freddo. Restare in terra nemica d'inverno logora.
- **Grandi spedizioni in terre povere** (rifornimento regionale scarso, P1.2.7) sommano fame, fatica e freddo: le condizioni che rendono plausibile un disastro alla 1812, senza imporlo.
- **Effetto sugli assedi di P1.3.2** (regole invariate):
  - i tempi d'arrivo crescono;
  - gli assedianti d'inverno in climi freddi si logorano di più e un assedio può essere tolto più spesso;
  - è la conseguenza voluta di «campagne dipendenti dal clima», ma va misurata (decisione D2).

## 7. Preparazione militare (fase 5 del brief, solo progetto)

| Elemento | Come si verifica | Effetto proposto | Dati esistenti |
|---|---|---|---|
| Equipaggiamento invernale | acquistato con beni del mercato (tessuti e pellicce, se la tabella delle merci li ha; da verificare in `goods.json`), un costo per reggimento | freddo × 0,5 | mercati P1.2.6/P1.2.7 |
| Riserve alimentari | giorni di viveri portati, comprati in grano prima della partenza | rifornimento pieno per N giorni in terra nemica | grano dell'esercito, già una domanda di mercato |
| Animali da trasporto | carriaggi per reggimento (un bene o un costo) | più velocità con il fango? no: più viveri portati, meno perdite di cavalleria per foraggio | nessuno: proposta |
| Ripari | quartieri d'inverno: provincia propria o amica, sviluppo alto | 0,3 sul freddo e sulla fatica | sviluppo, accesso |
| Infrastrutture | strade e ponti | fattore del terreno ridotto | nessun dato: **non inventare**; solo con una fonte |
| Esperienza | `Regiment::experience` (già esiste) | al più −20 % sull'esposizione | sì |
| Acclimatazione | zona climatica della provincia di reclutamento uguale a quella dove opera | −20 % sull'esposizione a quel clima | ricavabile dalla tabella dell'ambiente |
| Dottrina nazionale | **nessun bonus nazionale arbitrario**; solo ciò che discende dall'acclimatazione o da tecnologie future documentate | — | — |

## 8. IA (fase 6 del brief, solo progetto)
1. **Rischio di una campagna:**
   - prima di un ordine offensivo, stimare giorni e perdite del percorso con le condizioni previste giorno per giorno (il clima è una funzione del giorno: prevederlo costa poco);
   - rinunciare se le perdite climatiche previste superano una soglia (per esempio l'8 % dell'esercito).
2. **Partenze stagionali:** rinviare l'offensiva verso zone con fango o neve al primo mese con condizioni accettabili; mai partire per un passo innevato se c'è un'altra via entro +30 % di giorni.
3. **Interruzione:** con la fatica oltre 700 o il freddo estremo previsto nei prossimi 15 giorni, fermarsi o tornare verso la provincia amica più vicina con riparo.
4. **Svernare:** in autunno, nelle zone fredde, gli eserciti senza un obiettivo vicino vanno ai quartieri d'inverno (Dijkstra verso una provincia amica con riparo, come il rientro forzato).
5. **Preparazione:** comprare equipaggiamento e viveri prima di una campagna verso una zona fredda o povera (con la fase 5).
6. **Integrazione:**
   - nel ciclo mensile di `ai.cpp` (`command`), accanto a P1.2.5 e P1.2.8, senza riscrivere l'IA strategica;
   - `rested` guarderà anche la fatica;
   - l'IA delle battaglie campali (`assess_field`) **non va toccata**: vede solo i giorni e la potenza, che restano le sue misure.

## 9. Salvataggi (proposta di compatibilità, nessuna modifica ora)

| Dato | Persistente? | Proposta |
|---|---|---|
| Clima, condizioni del giorno | no | funzione del giorno: nulla da salvare |
| Tabella dell'ambiente | no (dati) | la sua impronta nei metadati del salvataggio; avviso se cambia |
| Fatica dell'esercito | sì | `Army::fatigue`, facoltativo (0 se manca), nel checksum solo se diverso da 0 |
| Progresso del tratto | sì | `ArmyOrder::leg_progress` in milionesimi del tratto, al posto di contare i giorni. Migrazione al caricamento: `leg_progress = days_marched ÷ leg_days di prima`. `days_marched` resta letto per i salvataggi vecchi |
| Logoramento climatico del mese | sì, se calcolato ogni giorno e applicato a fine mese | `Army::climate_loss_permille_month`, facoltativo |
| Preparazione (fase 5) | sì | campi facoltativi per esercito o reggimento |

- **Formato:** passerebbe a 20 con una migrazione **solo** per `leg_progress`: è l'unico dato che cambia significato. Gli altri sono campi nuovi facoltativi, come in P1.3.2.
- **Salvataggi vecchi:** si caricano con fatica 0 e l'ambiente attivo dal giorno dopo.
- **Checksum di un salvataggio vecchio:** invariato al caricamento.

## 10. Rischi e possibili regressioni

| Rischio | Perché | Come si misura o si previene |
|---|---|---|
| Campagne molto più lente, meno guerre concluse con conquiste | tratti più lunghi; `war_reach_days` fisso | confronto 10/50/100 anni: province occupate, capitali, durata delle guerre; eventualmente `war_reach_days` in giorni «di pianura» |
| Più logoramento e meno uomini | freddo, fatica | perdite per causa (rifornimenti, clima, battaglia) separate nel report; tetto mensile |
| Assedi di P1.3.2 tolti più spesso d'inverno | gli assedianti sono eserciti esposti | decisione D2: esporli o no; contatori per causa degli assedi tolti (mancano già, P1.3.2 §6) |
| Rientro forzato più lungo, eserciti «senza via» più a lungo | percorsi più lenti, passi innevati | `forced_return_no_way` nel report militare |
| A* non più esatto | un fattore < 1 | regola nel caricamento: fattori ≥ 1; test di confronto A* = Dijkstra |
| Determinismo fra macchine | virgola mobile nel clima | tabella intera precalcolata; nessun `double` nel calcolo giornaliero |
| Prestazioni | condizioni per esercito e per giorno; pesi dei percorsi | condizioni per provincia e giorno da una tabella (mese, poi interpolazione intera); pesi dei collegamenti ricalcolati una volta al giorno o al mese, non per ricerca |
| Economia toccata indirettamente | più reggimenti persi, più rinforzi pagati | nessuna regola economica cambia; il money report verifica la riconciliazione |
| Rappresentazione | la mappa non mostra il clima | fase di rendering a parte (modo mappa «clima»), non in queste fasi |
| Dati moderni presentati come storici | Köppen 1980–2016 | dichiarato in `environment.json` e nel catalogo delle fonti; `historical_offset` a 0 |

## 11. Riferimenti storici (verifica qualitativa)

Non si riproducono eventi: si controlla che le regole **possano** produrre situazioni simili. I numeri storici sono ordini di grandezza comunemente citati e incerti; nessuno entra nei dati.

| Caso | Che cosa insegna | Che cosa deve saper produrre il modello |
|---|---|---|
| Russia, 1812 | gran parte delle perdite avvenne **prima** dell'inverno, nell'avanzata estiva: malattie, caldo, fame, diserzioni, cavalli; la ritirata d'inverno completò il disastro | perdite estive da malattia, fatica e rifornimenti in terre povere, poi freddo: la somma devastante si ha solo con molti mesi lontano dalle basi |
| Carlo XII in Ucraina, inverno 1708–09 | un inverno eccezionale colpì un esercito lontano dalle basi | anomalia annua (facoltativa) più nessun riparo |
| Ritirata di Armfeldt in Norvegia, gennaio 1719 | migliaia di morti di freddo su un passo di montagna in pochi giorni | passo innevato più freddo estremo più nessun riparo: perdite alte in giorni, non mesi |
| Carlo X Gustavo sui Belt gelati, 1658 | il gelo può **aprire** una via | il ghiaccio toglie le penalità di fiumi e paludi (ponti di ghiaccio sul mare: fuori dal grafo terrestre, fase navale) |
| Carlo VIII (1494) e Francesco I (1515) attraverso le Alpi in estate, con l'artiglieria | le Alpi d'estate si passano, lentamente | passo alto d'estate: circa 2 volte i tempi, nessuna perdita climatica |
| Napoleone al Gran San Bernardo, maggio 1800 | un passo innevato si passa con fatica | passo innevato non chiuso: circa 5 volte i tempi, fatica alta |
| Spagna e Russia, guerre in terre scarsamente popolate | eserciti grandi muoiono di fame, piccoli vengono battuti | rifornimento regionale (P1.2.7) più malattie degli accampamenti grandi |

## 12. Piano di test

**Test unitari** (per ogni fase):
- **Clima:** temperatura deterministica; picco estivo a nord e invernale a sud; gradiente con la quota; escursione maggiore all'interno; Lisbona, Mosca e un passo alpino danno condizioni diverse lo stesso giorno; nessun numero dipende dal seme, salvo l'anomalia accesa.
- **Movimento:**
  - pianura d'estate uguale a oggi;
  - collina, foresta e montagna più lente;
  - passo innevato circa 5 volte;
  - fango su pianura e non su montagna rocciosa;
  - ghiaccio che toglie la palude;
  - fiume +1 giorno, 0 se gelato.
- **A*:** il percorso è uguale a quello di Dijkstra con i fattori; stesso percorso a parità di condizioni; un percorso alpino d'inverno cambia passo se ce n'è uno più basso.
- **Attraversamento montano:** un esercito sulle Alpi in luglio e in gennaio. Giorni e perdite crescono; nessuna perdita climatica in luglio.
- **Fatica:** cresce in marcia secondo terreno e stagione e cala a riposo; nessun effetto sotto la soglia; velocità e recupero del morale ridotti sopra; nessun effetto sulle battaglie.
- **Inverno:**
  - impreparato a −25 °C senza riparo: perdite alte ma sotto il tetto;
  - in quartieri d'inverno: basse;
  - stesso esercito in Mediterraneo: nessuna perdita da freddo;
  - nessun «modificatore Russia»: la stessa temperatura dà la stessa perdita ovunque.
- **Assedi:** le regole di P1.3.2 sono identiche, con i test di P1.3.2 invariati; l'esposizione degli assedianti segue la decisione D2.
- **Salvataggi:**
  - fatica e progresso del tratto in andata e ritorno;
  - un salvataggio di formato 19 si carica con il suo checksum;
  - impronta della tabella dell'ambiente.

**Simulazioni** (seed 1444 e 7, 10, 50 e 100 anni, `--check`, money e military report, salvataggio e caricamento a 50 anni):
- confronto con l'ambiente spento, che deve riprodurre i checksum di P1.3.2;
- perdite per causa (battaglia, rifornimenti, clima);
- giorni di marcia;
- assedi (durata, presi, tolti);
- capitali e province;
- durata delle guerre;
- eserciti fermi e «senza via»;
- riconciliazione del denaro: nessun residuo; spesa militare e rinforzi;
- casi notevoli nel report: le perdite climatiche maggiori, con provincia, mese e temperatura.

**Checksum:** con `environment.enabled: false` identici a P1.3.2, la condizione per accettare ogni fase.

## 13. Suddivisione in fasi di implementazione

| Fase | Contenuto | Gioco cambiato? | Criterio di accettazione |
|---|---|---|---|
| **E1** Dati | `aeternum_import environment`: tabella per provincia e per collegamento da ETOPO + Köppen + Natural Earth, con SHA-256; test della tabella | no (solo dati) | tabella riproducibile; verifica come al §2.3 su tutto il mondo |
| **E2** Clima | `sim/environment` con condizioni del giorno; diagnostica nel report (giorni di neve, fango, gelo per esercito); nessun effetto | no (checksum invariati) | test climatici; valori plausibili sulle province campione |
| **E3** Movimento | fattori di terreno e stagione in `leg_days` e nel progresso del tratto; fiumi; A* con pesi giornalieri; formato 20 per `leg_progress` | sì | test di movimento e di A*; simulazioni; IA invariata ma con i giorni nuovi |
| **E4** Fatica | fatica, riposo, effetti su velocità, morale e riposo dell'IA | sì | test di fatica; nessuna modifica alle battaglie |
| **E5** Sopravvivenza | logoramento climatico separato, ripari, tetto; report per causa | sì | test d'inverno; simulazioni; decisione D2 applicata |
| **E6** Preparazione | equipaggiamento, viveri, quartieri d'inverno, acclimatazione | sì | costi riconciliati nel money report; nessun bonus nazionale |
| **E7** IA | rischio, partenze stagionali, svernare, interruzione | sì | meno perdite climatiche dell'IA a parità di guerre; nessuna regressione su P1.2.x |
| **E8** Mappa | modo «clima», icone di neve e fango, tempi nel pannello dell'esercito | solo rendering | da verificare a vista |

**Decisioni da prendere prima di E1:**
- **D1:** autorizzare i dati ETOPO 2022 (NOAA) e Köppen-Geiger (CC BY 4.0) per l'importazione, o restare al livello A senza dati nuovi.
- **D2:** gli assedianti di P1.3.2 sono esposti al clima come ogni esercito (raccomandato: le regole degli assedi restano identiche, cambia solo la sorte degli eserciti) o esclusi.
- **D3:** se e quando la fatica toccherà la potenza in battaglia (è una regola delle battaglie campali: oggi esclusa).
- **D4:** un file `environment.json` nuovo (raccomandato) o una sezione di `military.json`.
