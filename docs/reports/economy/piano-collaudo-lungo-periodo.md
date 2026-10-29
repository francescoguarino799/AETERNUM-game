# Piano di collaudo di lungo periodo dell'economia (non eseguito)

**Stato:** pronto, **non eseguito**. Richiede l'autorizzazione a eseguire `aeternum_sim`.

## Strumento disponibile

`aeternum_sim` (`src/sim/main.cpp`) offre tre comandi.

- **`run [--campaign world_1444] [--seed N] [--days N | --until YYYY-MM-DD] [--log]`**
  - Installa **tutti** i sistemi: economia, valute, merci, rete, mercanti, politica
    commerciale, crisi, IA economica, eserciti e IA militare, diplomazia e IA diplomatica,
    dinastie e politica interna.
  - Corrisponde quindi allo scenario B. Lo scenario A, senza eserciti né diplomazia,
    richiede un'opzione che oggi non esiste.
  - Stampa a fine corsa un riepilogo: Stati più ricchi e più poveri, debiti e
    bancarotte.
  - Non controlla i bilanci e non scrive file. Il codice d'uscita 3 per anomalie
    contabili esiste solo per il comando `economy`.
- **`economy [--months N] [--out DIR] ...`**: lo studio economico della fase 3.1. Scrive
  `.md` e `.json` in `DIR` e **non installa** le fasi commerciali.
- **`paths`**: misura dei percorsi militari.

**Limite dello strumento.** `run` non produce le metriche elencate sotto e non verifica
i bilanci di merci e denaro. Prima del
collaudo serve un'estensione: un `--report FILE` che scriva le metriche in JSON a ogni
gennaio, o un comando dedicato. Anche questo richiede la tua autorizzazione.

In alternativa, le stesse metriche si raccolgono già con i test di misura
(`Integration.WorldMeasuresAndBalances` estesa a 50–100 anni), che non sono
`aeternum_sim`. Una corsa così lunga dentro la suite dei test però la rallenterebbe:
va tenuta fuori dalla suite ordinaria.

## Scenari

| Scenario | Sistemi | Durata | Semi |
|---|---|---|---|
| A. Pace economica | economia, valute, merci, rete, mercanti, politica, crisi, IA economica | 100 anni (1444–1544) | 3 |
| B. Campagna completa | A + eserciti, IA militare, diplomazia, dinastie, politica interna, eventi di corte | 100 anni | 3 |
| C. Shock | B con una guerra lunga tra due grandi Stati commerciali e un embargo | 20 anni | 1 |

## Metriche (ogni gennaio, per Stato e per regione)

- **Tesori:** in d.c. e in mesi di entrate (mediana, percentili 10 e 90); bancarotte e
  prestiti forzati.
- **Prezzi:** per merce e per mercato, distribuzione dei prezzi reali e nominali;
  quota di mercati ai limiti (0,25× e 4×).
- **Moneta:** livello dei prezzi, credibilità e cambio per valuta; inflazione annua.
- **Carenze:** province e Stati in carenza di beni essenziali; durata delle carenze.
- **Scambi:** volume tra mercati per merce, quota in contratti, capacità usata dei
  collegamenti.
- **Mercanti:** capitale per tipo (case, gilde, compagnie), utili, attori senza cassa.
- **Compagnie:** fondazioni, sopravvivenza, capitale, dividendi.
- **Credito:** prestiti erogati, ristrutturati, insolventi; capitale mancato.
- **Dogane:** entrate doganali per Stato; Stati con dazi; trattati.
- **Crisi:** numero, durata e cause per tipo.
- **Contabilità:** ogni anno, i bilanci di merci e denaro dei test.

## Costo previsto

Dalle misure dei test, un anno con le sole fasi economiche costa 0,2 s. Lo scenario A
richiede quindi circa 20 s per seme. Lo scenario B costa di più: con politica ed
eserciti circa 4 ms al giorno (studio di 100 anni della politica), cioè circa 150 s
per seme. Sono stime, non misure.

## Criteri di giudizio

1. **Contabilità:** zero anomalie in tutti gli anni (vincolante).
2. **Tesori:** la mediana non cresce senza limite. Il problema noto della fase 3.4 va
   misurato e il risultato decide un intervento.
3. **Prezzi:** meno del 10% dei mercati fermi a un limite per più di 5 anni.
4. **Carenze:** nessuna regione abitata in carenza permanente senza una causa (latitudine,
   guerra).
5. **Moneta:** almeno qualche valuta si muove nello scenario B (guerre e debiti); nessun
   livello dei prezzi oltre i limiti.
6. **Compagnie e credito:** si attivano in una parte degli Stati e sopravvivono, senza
   regali.
7. **Crisi:** ogni tipo compare almeno una volta in B o C, e le crisi finiscono.
8. **Prestazioni:** il costo per anno non cresce con gli anni (nessuna struttura che cresce
   senza limite).

## Output

- Un JSON per scenario e seme.
- Una relazione in `docs/reports/economy/collaudo-lungo-periodo.md` con tabelle e decisioni.
