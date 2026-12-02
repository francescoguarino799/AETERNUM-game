# Fase 2.15 — Araldica e bandiere

Revisione dello stato, **senza cambiare classificazioni**: nessuna fonte nuova verificata in questa fase, quindi nessuna
promozione e nessuna retrocessione.

## 1. Controllo

`build/ci/bin/aeternum_heraldry.exe check --report` sulla build finale:

```
nations 300, with symbol 142 (state 118, house only 24), verified 0, missing 158, images 170
historical status: MANCANTE 158 PERIODO_INCERTO 89 RICOSTRUZIONE_DOCUMENTATA 53
0 errors, 3 warnings
```

Le tre avvertenze erano già note e restano aperte:

| Avvertenza | Lettura |
|---|---|
| `austria_anteriore` ha la stessa immagine di `austria` | l'Austria anteriore portava le armi asburgiche: duplicato voluto, da distinguere solo con una fonte |
| `morea` ha la stessa immagine di `bizantino` | il despotato era dei Paleologi: stesso motivo |
| Q62623 per `norvegia`, `svezia`, `unione_kalmar` | l'unione di Kalmar ha un solo elemento Wikidata: associazione da rivedere, non un errore del disegno |

## 2. Origine dei 171 simboli (`data/heraldry/heraldry.json`)

| `design_type` | Simboli | Note |
|---|---:|---|
| `historical` (documento d'epoca) | 6 | ritagli d'archivio |
| `historical_reconstruction` (disegno moderno di un simbolo descritto dalle fonti) | 165 | di cui 3 disegnati con l'AI di Figma |
| `ai_original` | 0 | — |

Tutti i 171 hanno stato `candidate`: **nessuno è verificato da una persona** (verified 0).

### I tre disegni dello studio Figma (fase 2.12.2)

| Entità | Stato storico | Certezza | Origine dichiarata |
|---|---|---|---|
| `austria_interna` | PERIODO_INCERTO | bassa | `found_via: figma_ai`, file «AETERNUM — HERALDRY STUDIO» |
| `norvegia` | PERIODO_INCERTO | bassa | idem |
| `slesia` | PERIODO_INCERTO | bassa | idem |

Il blasone è attestato (per questo `historical_reconstruction`); il disegno è generato. Il controllo rifiuta già un disegno
Figma «ricostruzione documentata» o «verificato» senza una revisione umana. **Nessuna revisione umana c'è stata**: il
candidato A07 della 2.14 resta aperto.

## 3. Insegna provvisoria (158 nazioni)

Il riquadro del colore dello Stato con la cornice tratteggiata (fase 2.12.1) — candidato A04.

**Decisione: KEEP.** È ripetitivo, ma è onesto: dice «non abbiamo un simbolo» invece di inventarne uno. Sostituirlo con
158 stemmi generati produrrebbe proprio l'aspetto artificiale che questa fase deve togliere, e la regola del progetto
(`docs/heraldry.md`) vieta di presentare un disegno originale come storico. Si riduce solo cercando fonti, una nazione
alla volta.

## 4. Bandiere sulla mappa

Le bandierine sulle miniature degli eserciti usano lo stesso asset del pannello; nessun cambiamento. Nelle schermate a
zoom mondiale si vedono molte miniature (una per esercito): il problema è la densità, non il simbolo, ed è registrato in
`PHASE_2_15_CARTOGRAPHY.md`.

## 5. Che cosa resta da fare (fuori da questa fase)

- Revisione umana dei tre disegni Figma e dei 53 «ricostruzione documentata».
- Fonti per le 158 nazioni senza simbolo.
- Le tre avvertenze sopra.
