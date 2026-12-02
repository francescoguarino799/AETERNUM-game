# E4.5.1: consolidamento della guerra, della diplomazia e della successione

Questo documento dice perché le guerre di E4.5 duravano com'erano, che cosa è cambiato e che cosa resta aperto. Tutti i numeri vengono da corse del gioco senza grafica, confrontate per seed. Tabelle complete: [20 anni, 10 seed](../reports/war/durate-20-anni-10-seed.md) e [50 anni, 5 seed](../reports/war/durate-50-anni-5-seed.md). Si rigenerano con `aeternum_sim run --war-report FILE` e `node scripts/war_report.js`.

## Stato dei dati

| Categoria | Cosa comprende |
|---|---|
| Dati storici verificati | Nessuno in questa fase. |
| Riferimento da validare | Durata media di 2,5–3 anni e fasce per tipologia: indicati dal committente, non verificati. Le ricerche non hanno trovato una media pubblicata. |
| Parametri di bilanciamento | Tutti i valori nuovi di `military.json` (`war`) e `dynasty.json` (`succession`). |
| Scelte di progettazione | Niente durata minima; contese e abdicazioni senza estrazioni casuali; l'IA non usa annessione né incorporazione. |
| Risultati sperimentali | Durate, conteggi e costi di questo documento. |

## Perché le guerre duravano così

Le durate di E4.5 non erano una distribuzione: erano due picchi attorno a due orologi del codice.

| Semestre di durata | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 11+ |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| E4.5, guerre finite | 0 | 54 | 207 | 42 | 8 | 13 | 3 | 2 | 114 | 0 | 0 | 0 |
| E4.5.1, guerre finite | 20 | 138 | 93 | 39 | 37 | 24 | 23 | 22 | 14 | 1 | 3 | 15 |

Il semestre 2 è tra 1 e 1,5 anni, l'8 tra 4 e 4,5 anni.

| Causa | Effetto in E4.5 |
|---|---|
| `ai_peace_min_months = 12` | Nessuna trattativa prima di 12 mesi, poi quasi tutte subito. |
| `exhaustion_months = 48` | Pace bianca a data fissa: 26% delle guerre, mediana 4,16 anni. |
| Una battaglia valeva ±20 punti | Il termine era il rapporto tra vittorie, senza la dimensione degli Stati. Bastava per chiedere condizioni. |
| Una provincia costava la sua quota di sviluppo | Per una grande potenza era quasi gratis: mediana 1,09 anni contro 4,0 degli Stati minori. |
| Guerre per un alleato senza fine propria | Continuavano dopo la pace dello Stato difeso. |

## Che cosa decide ora

- **Logoramento di ciascun lato, ogni mese:** tempo, denaro che finisce, terra occupata, perdite rispetto a ciò che può arruolare, instabilità.
- **Mezzi per continuare:** terra, esercito con metà degli alleati, denaro, dimensioni rispetto al nemico. Più mezzi ha, meno sopporta di cedere.
- **Punteggio:** battaglie e perdite pesano in proporzione alla capacità dei due. Una provincia vale anche per ciò che è: capitale, città, obiettivo della guerra o no.
- **Chi vince continua** se guadagna terreno, se sta per prendere la capitale o se ha gli uomini per l'obiettivo. Si ferma se è stanco, senza denaro o senza altro da prendere.
- **Guerra inattiva:** senza combattimenti per 12 mesi finisce con lo status quo, per 6 se nessuno ha uomini. Questa è la soglia temporale rimasta e vale il 23% delle guerre.

Nessuna guerra è impedita o costretta da una data.

## Risultati

Durate in anni. Le percentuali valgono per i conflitti conclusi. Un conflitto riunisce le guerre iniziate insieme.

| 20 anni, 10 seed | n | Media | Mediana | Mediana KM | p10 | p25 | p75 | p90 | ≤6 m | ≤12 m | ≤24 m | ≤36 m | >5 a |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| E4.5 | 439 | 2,08 | 1,17 | 1,25 | 1,00 | 1,09 | 4,00 | 4,16 | 0% | 13% | 67% | 72% | 0% |
| E4.5.1 | 422 | 1,79 | 1,16 | 1,17 | 0,58 | 0,91 | 2,25 | 3,69 | 5% | 39% | 69% | 82% | 5% |

KM è la stima Kaplan-Meier, che conta le guerre ancora in corso a fine corsa.

| Per tipologia (conflitti, 20 anni) | n | E4.5, mediana | E4.5.1, mediana | E4.5.1, p10–p90 | Fascia indicata, anni |
|---|---:|---:|---:|---|---|
| Limitata tra Stati minori | 86 | 4,04 | 1,00 | 0,58–1,16 | 0,5–1,5 |
| Regionale | 310 | 1,17 | 1,50 | 0,58–3,67 | 1,5–3 |
| Coalizione | 24 | 1,83 | 4,42 | 0,59–7,86 | 4–7 |

| Grandi potenze (coppie, 20 anni) | n | E4.5, mediana | E4.5.1, mediana |
|---|---:|---:|---:|
| Tutte | 12 | 1,09 | 6,83 |

Il campione delle grandi potenze è debole: 10 coppie su 12 sono la stessa guerra dello scenario, Ungheria contro Ottomani. Solo Mamelucchi contro Qara Qoyunlu nasce in partita, 2 volte.

| Come finiscono (20 anni) | E4.5 | E4.5.1 |
|---|---:|---:|
| Capitolazione | 36% | 49% |
| Vittoria decisiva | 10% | 9% |
| Pace negoziata | 29% | 12% |
| Status quo | 26% | 3% |
| Guerra inattiva | – | 23% |
| Esaurimento | – | 3% (mediana 7,3 anni) |
| Con la pace dell'alleato | – | 1% |

**La media resta sotto il riferimento.** Tutte le guerre 1,81 anni, quelle davvero combattute 2,05, mediana 1,50. Non ho alzato alcun parametro per avvicinarla. Il mondo del gioco è fatto soprattutto di guerre tra Stati molto diversi, che è giusto finiscano presto, mentre il riferimento è ricavato soprattutto da conflitti europei.

**A 50 anni** (5 seed) la forma è la stessa: media 1,72, mediana 1,16, 3% oltre i 5 anni.

## Effetti collaterali

Medie su 10 seed, 20 anni. Tra parentesi i seed in aumento e in calo.

| Misura | E4.5 | E4.5.1 |
|---|---:|---:|
| Perdite per fame | 93.554 | 168.553 (10 / 0) |
| Perdite in battaglia | 37.104 | 66.470 (9 / 1) |
| Perdite per clima | 3392 | 4696 (9 / 1) |
| Mesi di esercito in terra nemica | 329 | 605 (10 / 0) |
| Province occupate | 189 | 307 (10 / 0) |
| Assedi vinti | 7,8 | 11,6 (10 / 0) |
| Rinforzi, uomini | 120.024 | 193.356 (9 / 1) |
| Uomini in armi, media | 222.241 | 217.243 (2 / 8) |
| Reddito, d.c./mese | 854 | 849 (1 / 9) |
| Stati con prestiti, media | 0,05 | 0,01 |
| Bancarotte a fine corsa | 0 | 0 |
| Province cedute per corsa | 38,3 | 28,7 |

Gli eserciti restano molto di più in terra nemica e la fame cresce dell'80%. Le finanze reggono, ma è il costo più grande di questa fase e va valutato.

## Diplomazia

- **Obiettivi:** tutti dichiarabili dal giocatore, con il motivo quando non sono disponibili. Muovono punteggio, richieste del vincitore e costi delle clausole.
- **Trattati:** il giocatore aggiunge e toglie clausole, vede costo e risposta attesa, e riparte da una controproposta.
- **Controproposte:** cambiano sostanza. Lo Stato tiene la capitale, cede ciò che costa meno, accorcia i pagamenti e offre denaro per la terra rifiutata.
- **Unioni:** struttura dinastica vera, descritta in [docs/dynasties.md](../dynasties.md).

Uso reale dell'IA in 15 corse: 14 guerre di liberazione nelle 10 corse a 20 anni, **nessuna dichiarazione di indipendenza**, nessuna guerra dinastica.

## Assedi e IA

`siege_outlook` prevede ritmo, clima, grano e collasso. I test mostrano decisioni diverse per clima, uomini, scorte e valore del luogo, e nessun divieto di calendario.

**Nel mondo reale l'effetto è quasi nullo:** 13,9 assedi giudicati sensati per corsa, nessun rifiuto registrato a 20 anni, 0,2 ritiri per corsa a 50 anni. La previsione funziona, ma le scorte reali bastano quasi sempre e il controllo stagionale di E4.4 agisce prima. La fame cresce soprattutto in marcia e in occupazione, dove questa previsione non arriva.

## Successione

Corse a 20 anni, media per corsa: 12,5 regni di minori, 1,6 contese aperte, 1,6 abdicazioni forzate, 1,4 pretese spente. **Nessuna guerra civile, nessun pretendente vittorioso**: a 50 anni ugualmente, e quei percorsi sono verificati solo dai test.

## Salvataggi e regressioni

| Verifica | Esito |
|---|---|
| Formato | 25 → 26, migrazione senza perdite: i dati mancanti valgono «nessuno» |
| Salva e ricarica | Identico al giorno 400 (seed 1444) e al giorno 900 (seed 7) |
| Determinismo | Due corse identiche, seed 1444 e 7 |
| `--without-war` | Identico a E4.4.1 su 10 seed |
| `--without-e451` | Identico a E4.5 su 10 seed |
| `--distance-only` | `4b79cfb8bfdf86b8` su 5 anni, invariato |
| Invarianti | 0 violazioni: 10 seed a 239 mesi, 5 seed a 599 mesi |

## Scenari storici

| Stato | Contenuto |
|---|---|
| Verificati dai test | Tre scenari sintetici: capitale bruciata nel freddo, smobilitazione dopo una grande guerra, sovrano catturato e riscattato. Non riproducono un evento storico. |
| Parziali | Le 15 guerre del 1444 partono dai dati, senza motivo documentato. |
| Non disponibili | Guerre specifiche del periodo 1444–1821, durate storiche per guerra, insediamenti reali. Non ho inventato nulla per coprirli. |

## Problemi aperti

1. La fame cresce dell'80%.
2. La previsione degli assedi quasi non cambia le decisioni nel mondo reale.
3. La media resta sotto il riferimento indicato, che è comunque da validare.
4. Il 23% delle guerre finisce per inattività, con una soglia temporale di progetto.
5. Poche guerre tra grandi potenze nascono in partita: l'IA attacca il vicino più debole.
6. L'IA non dichiara indipendenza né guerre dinastiche, e guerre civili e pretendenti vittoriosi non compaiono nel mondo.
7. Le contese possono colpire sovrani documentati poco dopo il 1444, e un'unione documentata può ritardare la fine storica di un regno: sono esiti controfattuali.
8. Le nuove schede non sono state viste nel gioco grafico: è verificata solo la loro logica.
9. L'IA non usa annessione né incorporazione. Le guerre coloniali non sono distinte: non ci sono dati per classificarle.
