# Fase 2.12.2 — asset prodotti con strumenti AI

## 1. Generatore di immagini

**Nessun generatore di immagini era disponibile** in questo ambiente di lavoro. L'unico connettore che ne offriva uno era
disconnesso. Nessuna immagine è stata generata da un modello, e nessun file dichiara il contrario.

Come prevede il brief, l'alternativa sono disegni vettoriali scritti a mano: `scripts/heraldry/design.js`. La geometria
(poligoni, archi, curve) è scritta dall'assistente come codice; lo stesso codice produce l'SVG e il PNG, con un
rasterizzatore del progetto a 4×4 campioni per pixel. Non c'è un prompt: c'è una specifica di disegno, cioè la
blasonatura della fonte, scritta nel registro in `generation_prompt` come «non applicabile (nessun prompt)».

## 2. Disegni originali (`ai_original`)

**Zero.** I motivi sono in [PHASE_2_12_2_DESIGN_RULES.md](PHASE_2_12_2_DESIGN_RULES.md) § 2: per le nazioni senza
simbolo un emblema inventato sarebbe preso per storico, oppure sarebbe uno stereotipo culturale. Il registro e i
controlli sono pronti a riceverne, sempre dichiarati e mai in classe A.

## 3. Disegni del progetto: 2 ricostruzioni da blasonatura

Non sono originali: riproducono armi che una fonte descrive. Sono quindi `historical_reconstruction`, con le scelte che
la fonte lascia aperte dichiarate.

| Entità | File | Blasonatura | Fonti | Scelte del disegno | Classe |
|---|---|---|---|---|---|
| Vallese | `assets/heraldry/vallese/coat_of_arms.{png,svg}` | partito d'argento e di rosso, senza stelle | vessillo di guerra dei vescovi di Sion dal 1220 circa; stelle dal XVI secolo (Wikipedia, «Coat of arms of Valais», rev. 1367093651) | quale colore stia a destra la fonte non lo dice: seguito lo stemma moderno; niente stelle | C |
| San Marino | `assets/heraldry/san_marino/coat_of_arms.{png,svg}` | d'azzurro, tre monti di verde sormontati da tre torri d'argento finestrate di nero, con piume d'argento | sigilli del XIV e XV secolo dell'Archivio di Stato (Wikipedia, «Coat of arms of San Marino», rev. 1342761310) | i sigilli non hanno colori: smalti dello stemma moderno; corona (dal 1560), rami e motto esclusi | C |

Ogni disegno registra:
- l'SVG (`design_file`) e le scelte (`design_rationale`);
- lo strumento (`generation_tool`) e il modello, «nessuno» (`generation_model`);
- la data (`generation_date`);
- i diritti (`license_status`);
- le fonti con la pagina e la revisione.

`build.js --offline --check` ridisegna e confronta i file byte per byte, quindi la pipeline è riproducibile.

## 4. Diritti

I due disegni sono opere del progetto, senza materiale di terzi: le blasonature sono descrizioni, non immagini.
L'autore materiale è un assistente AI. Il registro lo dice e aggiunge che la tutela d'autore di un'opera così prodotta
non è certa in ogni ordinamento. Non è stata assegnata una licenza CC0 o di pubblico dominio d'ufficio: in
`ASSETS_LICENSES.md` stanno come «opera originale del progetto», come le icone del progetto.

## 5. Che cosa conservare, per ogni disegno

| Cosa | Dove |
|---|---|
| File originale | l'SVG in `assets/heraldry/<entità>/` e il codice in `design.js` |
| Versione ottimizzata | nessuna: il PNG esce già alla misura del gioco |
| Versione nel gioco | il PNG |
| Rapporto di trasformazione | `conversion` nel registro e `ATTRIBUTION.md` |

Nessuna versione precedente è stata sovrascritta: sono file nuovi.
