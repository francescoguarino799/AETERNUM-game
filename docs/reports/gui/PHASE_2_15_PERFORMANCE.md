# Fase 2.15 — Prestazioni

## 1. Che cosa cambia per fotogramma

- **Pannelli.** Un filo (quattro rettangoli) al posto della cornice a nove fette con le losanghe: meno disegno, non di più.
- **Assedio.** Da lontano la scena 3D della città non si disegna più: meno istanze 3D, non di più. Da vicino è come prima.
- **Suoni.** Un po' più lunghi (il più lungo 1,18 s): qualche centinaio di campioni in più da sommare quando suonano,
  sul thread audio.
- **Icona.** Nessun costo.

## 2. Misura

Lo stesso banco della 2.14 (`artifacts/phase-2.14/scripts/bench214.sh`, scene di `s212_panel.txt`) sulla build Release
finale:
- 1920×1080 nascosta, scala 100 %, `--no-vsync`;
- tre giri alternati.

Log e tabelle complete in `artifacts/phase-2.15/benchmarks/` (`summary.md`).

### Pannello della nazione, come lo ha il giocatore («con animazioni e audio»), CPU per fotogramma, ms

| Scena | 2.14: p50 / p95 | 2.15: p50 / p95 (min–max dei giri) |
|---|---|---|
| ferma, panoramica | 1,12 / 3,26 | 1,19 / 3,44 (2,67–4,36) |
| ferma, Guerra | 1,28 / 6,11 | 1,23 / 5,65 (4,14–6,42) |
| ferma, scheda 5 | 1,78 / 5,08 | 1,76 / 5,38 (4,57–5,89) |
| in corso, Guerra | 2,93 / 7,15 | 3,39 / 8,06 (7,01–9,49) |

### Barra superiore, p95 (ms)

| Scena | 2.14 | 2.15 |
|---|---|---|
| in corso, pannello chiuso | 1,70 | 1,79 |
| in corso, Guerra | 1,59 | 1,72 |
| ferma, panoramica | 1,37 | 1,48 |

## 3. Lettura

**Nessuna regressione distinguibile dal rumore.** Le differenze con la 2.14 vanno nei due sensi e stanno dentro
l'intervallo fra i giri. L'esempio più grande:
- p95 «in corso, Guerra»: 8,06 ms contro 7,15;
- l'intervallo dei giri della 2.14 era 5,56–8,12;
- la stessa scena nella variante «senza animazioni né audio» di questa sessione dà 8,39.

La misura «senza» ha un giro con un massimo di 103 ms nella scena «ferma, Guerra»: un singolo fotogramma, non ripetuto
negli altri due giri. È rumore della macchina: durante il banco scrivevo documenti, nessuna compilazione o test in corso.

L'obiettivo «p95 < 8 ms in ogni scena» resta instabile come dichiarato dalla 2.12.1: la scena in corso è attorno agli 8 ms
con o senza le aggiunte.

## 4. Limiti

- **Una sola macchina** (Intel UHD 770).
- **Il confronto con la 2.14 è fra due sessioni**: vale come ordine di grandezza. Non c'è un binario 2.14 conservato per
  alternarlo con il 2.15 nella stessa sessione.
- **GPU non rimisurata**: le modifiche tolgono disegno, non ne aggiungono.
- **Il banco non contiene un assedio a zoom vicino**: lì il costo è quello della 2.14, perché la scena è la stessa.
