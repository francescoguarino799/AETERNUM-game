# Fase 2.15 — Direzione artistica

Le regole che le fasi 2.2–2.14 hanno applicato senza scriverle insieme, più le due che questa fase aggiunge. Valgono per
ogni schermata nuova.

## 1. Idea

**Una carta del Quattrocento su un tavolo di lavoro.** La carta (la mappa) è colorata, chiara, piena di nomi. Tutto il
resto è il tavolo: scuro, sobrio, con un solo metallo (l'oro). La pergamena compare solo per i documenti.

## 2. Proporzioni del colore: 60 / 25 / 15

| Quota | Che cosa | Token |
|---|---|---|
| 60 % | la carta: colori degli Stati, mari, rilievo | colori della mappa (`docs/political-map.md`) |
| 25 % | il tavolo: barra, colonne, pannelli | `surface.primary`, `surface.secondary`, `surface.raised`, `surface.sunken` |
| 15 % | i segni: oro per bordi, selezione, focus, titoli; pergamena per i documenti | `accent.gold`, `surface.document`, `ink.document` |

Rosso, verde e giallo funzionali sono per lo stato (perdita, guadagno, avviso), mai per decorare, e mai da soli
(sempre con parola o icona, `PHASE_2_14_ACCESSIBILITY.md`).

## 3. Tipografia

| Uso | Carattere |
|---|---|
| Titoli, nomi sulla carta (maiuscole spaziate per Stati e regioni, minuscolo per luoghi) | IM FELL English (OFL) |
| Testo, cifre, pulsanti | Source Sans 3 (OFL) |

Due caratteri, nessun terzo. La scala è quella dei token (`font.xs`–`font.display`). Le maiuscole spaziate solo sulla
carta e nei titoli: è la convenzione delle carte incise (riferimento R3), non uno stile per i pulsanti.

## 4. Ornamento — regola nuova della 2.15

**L'ornamento segna un momento, non una superficie.**
- **Pannelli** (superfici di lavoro, ce ne sono molti, restano aperti): un filo d'oro al 60 %, 1 unità.
- **Finestre** (domande, pausa, documenti: si aprono e si chiudono): l'ornamento con la doppia linea e le losanghe.
- **Carta**: la rosa dei venti in un angolo, come sulle carte nautiche (riferimenti R2, R5). Nessun altro fregio.

Prima il gioco metteva l'ornamento su ogni pannello: era l'unico ornamento e si ripeteva (candidato A08 della 2.14).

## 5. Scala dei disegni sulla mappa — regola nuova della 2.15

**Una scena grande solo dove la carta è grande.** Le scene in 3D (la città assediata con le macchine) compaiono solo da
vicino, alla stessa scala da tavolo delle figure degli eserciti. Da lontano resta il segno compatto. Prima la città
assediata copriva diverse province a zoom continentale.

Le miniature non sono in scala geografica, per scelta della fase 2.x: hanno una dimensione minima in pixel, come i
soldatini su un tavolo. Anche da vicino la città copre quindi la sua provincia e il suo nome (`PHASE_2_15_CARTOGRAPHY.md`,
C01b).

## 6. Che cosa evitare (anti-slop)

| No | Perché |
|---|---|
| Gradienti decorativi, vetro smerigliato, ombre morbide | non appartengono né alla carta né al tavolo |
| Pillole e badge arrotondati per tutto | i raggi sono tre e piccoli: 3, 6, 10 |
| Griglie di riquadri tutti uguali | una lista con gerarchia si legge meglio (candidato A05: vedi `PHASE_2_15_UI_REFINEMENT.md`) |
| Ornamento ripetuto | vedi la regola 4 |
| Disegni generati presentati come storici | regola del progetto (`docs/heraldry.md`) |
| Imitare EU4 | `PHASE_2_15_REFERENCE_CATALOG.md`, sezione 3 |

## 7. Suono

Materiali del tempo (legno, carta, sigillo, bronzo, tamburo), code brevi come in una stanza, nessuna musica finché non ci
sono composizioni con licenza (`PHASE_2_15_AUDIO.md`).
