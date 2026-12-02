# Fase 2.12 — revisione umana: stato e istruzioni

## Stato

- **Decisioni umane registrate: 0.** `data/heraldry/human_review.json` non contiene decisioni. Tutti i 158 simboli sono
  `pending_review`.
- **Proposte dell'assistente: 24** (`data/heraldry/review_proposals.json`, `proposed_by: "assistant:claude"`):
  - 9 `approve`;
  - 1 `reject`;
  - 14 `needs_research`.

  Non sono decisioni e non sono contate come approvazioni.
- `review_inventory.js` mostra affiancati, per ogni simbolo:
  - `proposed_decision` (l'assistente);
  - `human_review.status` (una persona);
  - `review_notes`.

  Il rapporto conta separatamente proposte e decisioni.

## Materiale per chi rivede

Tutto in `artifacts/phase-2.12/heraldry/`:
- **`review.html`**: gruppi `01_grandi_potenze` e `02_stati_in_guerra_1444` per primi. Per ogni simbolo:
  - la scheda completa;
  - la proposta con motivazione e prove;
  - per i simboli d'archivio, l'originale e il ritaglio affiancati.
- **`sheets/*.png`**: fogli di confronto per gruppo.
- **`schede_gruppi_A_B.json`**: le 24 schede con tutti i campi.
- **`decisioni_da_compilare.json`**: un modulo per ogni simbolo dei gruppi 01 e 02, con la proposta già scritta e i campi
  della decisione vuoti.

## Come registrare una decisione

1. Aprire `review.html` e leggere la scheda, le prove e i limiti.
2. In `decisioni_da_compilare.json`, per ogni simbolo deciso, compilare:
   - `decision`: `approved`, `rejected` o `needs_research`;
   - `reviewer`: la propria identità, nella forma `person:<nome>` o `github:<utente>`;
   - `date`: la data della decisione (AAAA-MM-GG);
   - `note`: il motivo.
3. Copiare le voci compilate, senza i campi `*_assistente`, nell'elenco `decisions` di
   `data/heraldry/human_review.json`, poi ricostruire e controllare:

   ```
   node scripts/heraldry/build.js .
   build/ci/bin/aeternum_heraldry.exe check --report
   node scripts/heraldry/review_inventory.js .
   ```

   Una decisione con un revisore che non sia `person:` o `github:` viene ignorata e contata a parte da
   `review_inventory.js` (`ignored_not_by_a_person`). Il controllo del registro la rifiuta (`heraldry.verified_by`).

Nessuna decisione è stata scritta dall'assistente. Non si usa `assistant:claude` come revisore, e non sono stati inventati
nomi né date.
