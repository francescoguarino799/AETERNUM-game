# AETERNUM — Consolidamento di E4.3: controllo territoriale e CHELSA `hurs`, `sfcWind` (4 novembre 2026)

Nessuna regola di gioco è cambiata: si modifica solo il rapporto militare. E4.4 non è iniziata. `hurs` e `sfcWind` non sono scaricati né integrati.

**Convenzioni:** [M] misurato; [T] verificato da un test; [L] letto nel codice; [F] letto su una fonte; [NV] non verificato.

## Parte A — `incoherent_controller`

### A.1 Come funziona il territorio [L]

| Concetto | Dove | Significato |
|---|---|---|
| `owner` | `ProvinceState` | proprietario. **La simulazione non lo cambia mai**: cessioni e annessioni non esistono. Solo l'editor lo modifica |
| `controller` | `ProvinceState` | chi la tiene di fatto; vuoto = il proprietario. Lo cambia `occupy`, lo azzera `occupy` (liberazione) e `make_peace` |
| `Occupation` | `GameState::occupations` | un'occupazione o un assedio **in corso**, prima che il controllo cambi |
| `taken_from` | `GameState` | a chi è stata tolta in partita (P1.2.1) |

**Ciclo:**
1. `declare_war` o l'alleanza difensiva aggiungono una relazione `war`.
2. Un esercito fermo in una provincia tenuta da un nemico apre un'`Occupation`: `at_war(esercito, titolare di fatto)`.
3. Dopo 30 giorni, o a fine assedio per una capitale, `controller` cambia e `taken_from` registra il titolare precedente.
4. La guerra finisce solo con `make_peace`: nessun trattato, nessuna cessione.
5. `make_peace` restituisce la provincia se la guerra era con il proprietario, o se era stata tolta al nemico e non c'è guerra con il proprietario.

**Il caso di terzi:** il punto 2 guarda il titolare di fatto, non il proprietario. Se A è in guerra con B e B tiene una provincia di C, A può toglierla a B restando in pace con C. È una regola documentata (`docs/military.md`, «Pace e occupazioni»), e un invariante la controlla.

**Rivolte e guerre civili:** non toccano le province. Stati subordinati e alleanze danno accesso, non controllo. I salvataggi conservano `controller`, `occupations` e `taken_from`.

### A.2 Il contatore precedente

`incoherent_controller` contava **giorni-provincia**, non casi: controllore non in guerra con il proprietario, esclusi i controlli dei dati. Includeva quindi i controlli di terzi leciti, come già annotato in `MILITARY_LONG_RUN_REPORT.md`.

### A.3 Misure [M]

20 anni, `world_1444`, con invarianti ogni mese. Valori in giorni-provincia.

| Seme | Configurazione | Contatore vecchio | Terzi in guerra | Guerra col proprietario | Non aggiornati dopo la pace | Incoerenti | Non classificabili |
|---:|---|---:|---:|---:|---:|---:|---:|
| 1444 | sola distanza | 290 | 290 | 113.751 | 0 | 0 | 0 |
| 1444 | E4.1 | 309 | 309 | 117.449 | 0 | 0 | 0 |
| 1444 | E4.1-E4.2 | 2.451 | 2.451 | 94.200 | 0 | 0 | 0 |
| 1444 | E4.1-E4.3 | 2.597 | 2.597 | 101.112 | 0 | 0 | 0 |
| 7 | sola distanza | 2.808 | 2.808 | 135.868 | 0 | 0 | 0 |
| 7 | E4.1 | 3.023 | 3.023 | 149.695 | 0 | 0 | 0 |
| 7 | E4.1-E4.2 | 6.516 | 6.516 | 112.293 | 0 | 0 | 0 |
| 7 | E4.1-E4.3 | 5.071 | 5.071 | 102.025 | 0 | 0 | 0 |
| 99 | sola distanza | 1.121 | 1.121 | 107.317 | 0 | 0 | 0 |
| 99 | E4.1 | 487 | 487 | 84.063 | 0 | 0 | 0 |
| 99 | E4.1-E4.2 | 807 | 807 | 105.383 | 0 | 0 | 0 |
| 99 | E4.1-E4.3 | 807 | 807 | 105.441 | 0 | 0 | 0 |

Civili: 0 ovunque. I controlli dello scenario valgono 61.767-80.406 giorni-provincia e sono dati, non errori. Invarianti: 239 mesi per campagna, 0 violazioni.

| Seme | Configurazione | Episodi di terzi | Durata media / massima (giorni) | Province | Controllori | Con un alleato del proprietario | Primo caso |
|---:|---|---:|---:|---:|---:|---:|---|
| 1444 | sola distanza | 1 | 290 / 290 | 1 | 1 | 0 | 1444-04-17 |
| 1444 | E4.1-E4.3 | 8 | 325 / 857 | 4 | 2 | 0 | 1444-06-02 |
| 7 | sola distanza | 3 | 936 / 1.385 | 3 | 2 | 2 | 1444-04-17 |
| 7 | E4.1-E4.3 | 12 | 423 / 1.117 | 5 | 3 | 6 | 1444-06-02 |
| 99 | sola distanza | 2 | 561 / 831 | 2 | 2 | 0 | 1444-04-17 |
| 99 | E4.1-E4.3 | 5 | 161 / 418 | 2 | 2 | 0 | 1444-06-02 |

Primo caso in tutte le campagne: `chn_inner_mongol`, di YUA, tenuta da OIR nei dati, presa da MIN in guerra con OIR. La data slitta da aprile a maggio con E4.1 e a giugno con E4.2, cioè con il tempo di marcia.

### A.4 Causa

**Non è un errore logico.**
- Il contatore coincide giorno per giorno con la classe «terzi con guerra in corso».
- Nessun controllo è sopravvissuto alla pace, in nessuna campagna.
- Il confronto «290 contro 807-5.071» metteva a fronte semi diversi: senza ambiente il seme 7 ha già 2.808 e il seme 99 ne ha 1.121, più del proprio 807 con ambiente.

**L'aumento esiste ma è modesto e rumoroso.** Media dei tre semi: 1.406 sola distanza, 1.273 E4.1, 3.258 E4.1-E4.2, 2.825 E4.1-E4.3. Il salto viene con la **fatica (E4.2), non con l'esposizione**. Sono pochi episodi lunghi, pari allo 0,3-5,5 % dei giorni di occupazione, e **tre semi non bastano a dimostrare una causa**: le campagne divergono presto. L'ipotesi delle operazioni più lunghe è compatibile con i dati, non provata.

### A.5 Correzione

Nessuna regola modificata e nessuna occupazione cancellata. Il rapporto militare ora distingue:
- `third_party_control_days`: il vecchio numero, lecito.
- `never.incoherent_controller`: solo ciò che le regole non spiegano.
- Sezione `control`: giorni per classe, primi casi, durate, province, casi insoliti con la loro storia.

Un test verifica che un controllo rimasto senza guerra venga segnalato e non corretto.

### A.6 Che cosa resta da decidere, non da correggere

Un **alleato del proprietario** che libera una provincia la tiene per sé fino alla pace (6 episodi su 12 nel seme 7). È la regola documentata, ma è una scelta discutibile. Possibile proposta futura: restituirla al proprietario alleato. Cambierebbe il gioco, quindi non è applicata.

## Parte B — CHELSA `hurs` e `sfcWind`

### B.1 Disponibilità [M]

| Verifica | `hurs` | `sfcWind` |
|---|---|---|
| File 1991-2018 | **336 su 336** | **336 su 336** |
| Dimensione intera | 138,9 GiB | 100,0 GiB |
| **Fino al livello 2′** | **15,31 GB** (44,7-46,8 MB a file) | **7,65 GB** (22,5-23,0 MB a file) |
| Data sul server | 5 settembre 2025 | 25 agosto 2025 |

- **Totale reale: 22,96 GB (21,39 GiB) per 672 file.** La cifra viene dalle intestazioni di tutti i file, non da una stima.
- **Metodo:** `https://os.unil.cloud.switch.ch/chelsa02/chelsa/global/monthly/`, senza account. HTTP Range verificato: due pezzi coincidono con l'intero. `fetch_chelsa` accetta già `-Var` e `-LastYear` e riprende da `.part`.
- **SHA-256:** nessun hash ufficiale trovato. Si può fissare un lock locale, come per le altre variabili.
- **Mesi mancanti:** [Brun et al. 2022](https://essd.copernicus.org/articles/14/5573/2022/) descrivono questi prodotti almeno per il 1980-2018 [F]. La pagina CHELSA indica 1979-2021 per l'insieme. La fine ad aprile 2019 non è spiegata in ciò che ho letto, quindi è parzialmente documentata.

### B.2 Qualità: 8 mesi per variabile [M]

| | `hurs` | `sfcWind` |
|---|---|---|
| Formato, 16 file | GeoTIFF integri, 16 bit, DEFLATE, predittore 2, 10.800 × 5.220 | uguale |
| Unità, scala, NoData | %, 0,01, 65535 | m/s, 0,01, 65535 |
| Copertura | tutte le celle, anche mare, fino a −89,98° | solo terra, 81,52° N - 56,58° S (74,5 % NoData) |
| Minimo-massimo | 17,16 - 103,87 | 0 - 34,82 |
| Mediana (p1-p99) | 62-64 (34-100) | 3 (0-10) |

| Classe | `hurs` | `sfcWind` |
|---|---|---|
| Validi | ≤ 100 % | fino a 15 m/s |
| **Sospetti** | **sopra 100 %**: 0,07-0,23 % delle celle, massimo 103,87 | **sopra 15 m/s**: 545-2.790 celle; sopra 25 m/s: 0-83 |
| Non validi | nessuno trovato | **zero esatto**: 23-28 celle, sempre negli stessi punti dell'Artico canadese |
| Mancanti | nessuno | mare, Antartide, sopra 81,5° N |

- **Oltre il 100 %:** soprattutto a 55-85° N in inverno e in Antartide in luglio, le zone più fredde. Brun et al. descrivono una trasformazione logistica che dovrebbe impedirlo: **la causa non è accertata**, potrebbe riguardare un calcolo diverso. Nessun taglio applicato.
- **Venti estremi:** sempre gli stessi punti, in Patagonia (−73,45, −51,42: 31-35 m/s in gennaio) e Groenlandia orientale. Sono campi di ghiaccio, poco rilevanti per il gioco, ma una media mensile così alta è sospetta.
- **Regioni plausibili nell'ordine:** Sahara 35-46 %, Amazzonia 67-72 %; Amazzonia 1 m/s, Mare del Nord 4-6 m/s, Alpi 3 m/s.
- **Copertura per province:** 10 su 2.934 senza vento nel punto etichetta, fra cui Antartide, isole sub-antartiche e un parco della Groenlandia [M].

**Controllo con le stazioni: non è una validazione.** Un solo anno e una sola cella, contro normali 1991-2020 di tabelle su Wikipedia:

| Luogo | Mese | CHELSA | Tabella |
|---|---|---:|---:|
| Manaus | gennaio 2010 | 67,8 % | 84,8 % |
| Manaus | luglio 2005 | 66,4 % | 77,4 % |
| Mosca | gennaio 2010 | 77,4 % | 85 % |
| Mosca | luglio 2005 | 59,9 % | 74 % |
| Bassora | gennaio 2010 | 55,0 % | 66,3 % |
| Bassora | luglio 2005 | 30,5 % | 21,8 % |

**CHELSA appare compressa:** più bassa dove è umido, più alta dove è secco. Coerente con l'errore medio di 10,81 punti e con la correlazione sotto 0,8 in inverno dichiarati da Brun et al. Per il vento dichiarano r ≥ 0,74, peggiore delle interpolazioni da stazione [F].

### B.3 Compatibilità con l'importatore [L, M]

`GeoTiff` e `cog-prefix` funzionano senza modifiche [M]. **Modifiche minime:**
- `check_chelsa_file` e `chelsa_value_ok` oggi vogliono scala 0,1 e valori da temperatura: servono una tabella per variabile e una lista separata.
- Una seconda lista di file 1991-2018 e un lock proprio.
- Vento: province senza celle a `Missing`, mai zero.

**Proposta, non implementata:** un file separato `atmosphere.aeatm`, con medie per provincia, gruppo di terreno e fascia. `climate.aeclim` non cambia. Variabili originali conservate, periodo dichiarato.

### B.4 Formule

Ricostruite in un prototipo fuori dal progetto; nel gioco andrebbero in C++20, senza thermofeel.

| Indice | Formula | Fonte | Limiti | Controllo |
|---|---|---|---|---|
| Wind Chill | `13,12 + 0,6215 T − 11,37 v^0,16 + 0,3965 T v^0,16`, T in °C, v in km/h a 10 m | Osczevski e Bluestein 2005 | T ≤ 10 °C, v > 4,8 km/h; volto nudo, 1,4 m/s | −10 °C e 20 km/h → −17,9 |
| Wet Bulb | `T·atan(0,151977·√(UR+8,313659)) + atan(T+UR) − atan(UR−1,676331) + 0,00391838·UR^1,5·atan(0,023101·UR) − 4,686035` | Stull 2011 | UR 5-99 %, −20…50 °C, livello del mare | 20 °C e 50 % → 13,70 |

**Non ho potuto leggere gli articoli originali** (accesso negato dagli editori): ho i testi delle formule da thermofeel e da fonti secondarie. Prima di scriverle nel gioco serve il testo originale. thermofeel non è stato eseguito: Python manca su questa macchina.

**Che cosa darebbero, sui campioni [M]:**

| Luogo | Mese | Minima o massima | Vento o umidità | Indice |
|---|---|---:|---:|---:|
| Novgorod | gennaio 2010 | −15,4 °C | 3,13 m/s | WCT −22,3 |
| Mosca | gennaio 2010 | −19,1 °C | 1,99 m/s | WCT −24,8 |
| Gran San Bernardo | gennaio 2010 | −19,6 °C | 5,18 m/s | WCT −29,7 |
| Bassora | luglio 2005 | 47,4 °C | 30,5 % | Wet Bulb 31,6 |
| Dacca | luglio 2005 | 31,0 °C | 67,7 % | Wet Bulb 26,1 |
| Manaus | luglio 2005 | 29,7 °C | 66,4 % | Wet Bulb 24,7 |

- **Wind Chill:** sposta quasi tutto di 5-10 °C e distingue i luoghi ventosi. Beneficio modesto ma reale, che richiederebbe di ritarare le soglie.
- **Wet Bulb: il risultato è il contrario di ciò che si cercava.** Bassora risulta più «umida» di Dacca e Manaus. Associare l'umidità media alla massima media è sbagliato, perché nelle ore più calde l'umidità è più bassa; in più l'umidità di CHELSA è compressa. **Con questi dati il Wet Bulb non distingue il caldo umido in modo affidabile.**

### B.5 Coerenza temporale [M]

Scarto del riferimento 1991-2018 rispetto a 1991-2020, per cella e mese, alla panoramica 16′:

| Variabile | Media pesata | Massimo |
|---|---:|---:|
| `tas` | da −0,019 a −0,033 °C | 0,644 °C |
| `tasmin` | da −0,019 a −0,032 °C | 0,728 °C |
| `tasmax` | da −0,019 a −0,032 °C | 0,686 °C |
| `pr` | da −0,54 a +0,27 % | 98 % in celle aride |

**Regola proposta:** ogni indice combinato usa la stessa finestra 1991-2018 per tutte le sue variabili, calcolata all'importazione. Le soglie attuali di E4.3 restano su 1991-2020. Nessun dato 2019-2020 inventato.

**Clima storico:** ModE-RA dà solo temperatura e pioggia usate qui. Umidità e vento resterebbero moderni per ogni anno, senza variazioni storiche inventate.

## Parte C — Decisioni

**A.** Nessun errore di stato. Solo correzione della metrica.

**B. Raccomandazione:**
- `sfcWind`, 7,65 GB: utile, da scaricare quando autorizzi la revisione del freddo.
- `hurs`, 15,31 GB: **non ora.** Prima un confronto con stazioni, poi un'eventuale decisione. Con i dati attuali il Wet Bulb peggiorerebbe la distinzione che dovrebbe dare.
