# Matrice di completamento (audit del 29 ottobre 2026)

## Metodo

Ogni area riceve:
- un **peso** (totale 100), secondo quanto conta in un grand strategy 1444–1821 completo;
- tre punteggi da 0 a 100.

| Punteggio | Domanda |
|---|---|
| **Implementazione** | quanta parte del sistema necessario esiste nel codice ed è integrata? |
| **Verifica** | quanto è provata: test, misure, prove con il gioco, revisione umana dei dati? |
| **Completezza ludica** | quanto contribuisce già a una partita interessante, comprensibile e completa? |

I sistemi fondamentali **assenti valgono 0** con il loro intero peso: non si fa la
media sulle sole funzionalità esistenti.

**Indicatori:**
- Completezza tecnica = Σ peso × implementazione.
- Verifica = Σ peso × verifica.
- Completezza del gameplay = Σ peso × completezza ludica.
- Completezza storica e dei contenuti: calcolata a parte (sotto).
- **Complessiva** = 0,35 × tecnica + 0,40 × gameplay + 0,25 × contenuti.

## Matrice

| # | Area | Peso | Impl. | Verifica | Ludica | Confidenza | Motivazione | Evidenze |
|---|---|---:|---:|---:|---:|---|---|---|
| 1 | Motore, rendering, mappa | 8 | 80 | 70 | 70 | alta | SDL3/OpenGL 3.3 stabile, terreno, confini, testo, minimappa, 9 modalità | `src/render`, `src/app`; G1, G6–G8, G11 |
| 2 | Province e geografia | 6 | 85 | 30 | 60 | alta | 2934 province, zone di mare, adiacenze; confini tutti «draft» | `data/world/provinces`; 2888 draft, 0 verified |
| 3 | Tempo, salvataggi, determinismo | 7 | 85 | 80 | 75 | alta | 15 formati con migrazioni, checksum, test di riproducibilità | `src/sim/save.*`; G13–G14; test |
| 4 | Stati e dati del 1444 | 8 | 65 | 15 | 50 | media | 300 Stati; 1217 province senza titolare; Americhe quasi vuote; nessuna revisione umana | `campaign.json`; G4–G5, G8, G20 |
| 5 | Governo, politica interna, dinastie | 7 | 60 | 45 | 35 | media | 13 regimi, fazioni, crisi, successioni; mai giudicato in partita | `src/sim/politics.*`, `dynasty.*`; G9 |
| 6 | Economia di base | 6 | 75 | 70 | 35 | alta | conti, tasse, prestiti, bancarotta; accumulo dei tesori irrisolto | `src/sim/economy.*`; G13, G17 |
| 7 | Moneta, merci, mercati, rete, mercanti, politica commerciale, crisi | 8 | 75 | 70 | 30 | media | fasi 1–6 integrate e con i bilanci testati; mercati troppo grandi, valori piccoli, nessun collaudo lungo | `src/sim/{currency,goods,trade,merchants,policy,crises}.*`; G12, G15–G16 |
| 8 | Diplomazia | 7 | 55 | 50 | 35 | media | azioni e IA attive; manca il sistema di trattati di pace e di obiettivi di guerra | `src/sim/diplomacy.*`; G13, G18 |
| 9 | Guerra terrestre | 12 | 35 | 40 | 20 | media | reclutamento, movimento, battaglie, occupazione; niente assedi, logistica, logoramento, obiettivi di guerra; nessuna armata iniziale | `src/sim/military.*`; G22 |
| 10 | Guerra navale | 5 | 0 | 0 | 0 | alta | assente: solo la struttura dei blocchi | `naval_blockades` |
| 11 | Intelligenza artificiale | 8 | 40 | 35 | 25 | bassa | regole locali per economia, esercito, diplomazia, dazi; nessuna strategia | `src/sim/ai.cpp`, regole IA nei moduli |
| 12 | Interfaccia e leggibilità | 8 | 60 | 30 | 45 | media | 12 schede reali, HUD, diario; testi piccoli e tagliati, legende vecchie, incoerenze tra schede; mai provata da una persona | G9–G11, G15, G19 |
| 13 | Contenuti dinamici (eventi, decisioni) | 5 | 30 | 20 | 15 | media | 168 eventi datati, eventi di corte in Lua | `data/history`, `court_events.*` |
| 14 | Qualità, rilascio, CI, documentazione | 5 | 50 | 40 | 30 | alta | 628 test, documentazione ampia; zero commit, CI mai eseguita, niente audio, multigiocatore, mod | git; G21 |
| | **Totale pesi** | **100** | | | | | | |

### Indicatori risultanti

| Indicatore | Calcolo | Valore |
|---|---|---:|
| Completezza tecnica | Σ peso × implementazione = 5740 / 100 | **57%** |
| Verifica | Σ peso × verifica = 4365 / 100 | **44%** |
| Completezza del gameplay | Σ peso × ludica = 3810 / 100 | **38%** |

## Completezza storica e dei contenuti

| Componente | Peso | Punteggio | Motivazione |
|---|---:|---:|---|
| Confini e geografia storica | 25 | 35 | province su unità moderne, nessun confine del 1444 verificato |
| Stati e territori del 1444 | 25 | 55 | 300 Stati con fonti; 1217 province senza titolare; Americhe scarne |
| Governanti e dinastie | 15 | 50 | 170 su 300 sovrani storici, gli altri generati e dichiarati |
| Relazioni iniziali | 10 | 40 | 15 guerre, vassallaggi, unioni; da verificare |
| Risorse ed economia storica | 15 | 10 | tutto di progetto, nessun dato storico |
| Eventi e storia dinamica | 10 | 20 | 168 eventi datati; mancano le grandi svolte 1444–1821 |
| **Totale** | **100** | **38%** | revisione umana dei dati: **0%** (tutto «draft» o «disputed») |

## Percentuale complessiva

**0,35 × 57 + 0,40 × 38 + 0,25 × 38 = 44,7 → 45%**, con incertezza di circa **±8
punti**.

Le aree meno certe sono l'IA, la completezza ludica e l'interfaccia, perché nessuna
persona ha giocato una partita.

**Perché 45% è ragionevole.**
- Le fondamenta (motore, mappa, tempo, salvataggi) e l'economia sono avanti.
- Mancano però tre pilastri del genere: guerra completa (assedi, logistica, flotte), IA
  strategica e contenuti storici verificati.
- Pesano insieme 38 punti e oggi contribuiscono pochissimo.

## Confronto con la valutazione precedente

`ROADMAP.md` divide il progetto in 8 macro-fasi:

| Macro-fase | % |
|---|---:|
| Fondamenta e mondo | 74 |
| Campagna giocabile | 93 |
| Governo ed economia | 63 |
| Diplomazia e guerra | 57 |
| Profondità strategica | 0 |
| Storia e mondo dinamico | 41 |
| IA | 39 |
| Interfaccia e rilascio | 16 |

La media semplice è 48%. Le differenze principali:
- **«Campagna giocabile» al 93% è troppo alta.** Una campagna si avvia, ma senza assedi,
  flotte e obiettivi di guerra non si gioca davvero.
- **«Interfaccia e rilascio» al 16% è troppo bassa per l'interfaccia** (12 schede
  funzionanti), **ed è giusta per il rilascio** (zero commit, CI mai eseguita).
- **La nuova matrice pesa i sistemi assenti** (marina 5, guerra terrestre 12) invece di
  farne la media per macro-fase: per questo il totale scende da 48 a 45.
