# P2-R — Accettazione dei simboli da parte del proprietario

## 1. Decisione

Il **proprietario del progetto** ha deciso, il 2 dicembre 2026, di **accettare tutti i simboli dell'inventario
araldico della Priorità 2 per l'utilizzo nel gioco**. Nessun simbolo è escluso, rifiutato o lasciato in sospeso.

La decisione è stata registrata su sua istruzione esplicita. Il revisore è l'identità di progetto `project_owner`:
nessun nome di persona inventato.

## 2. Numeri effettivi (riconciliati con il registro corrente)

| | Simboli |
|---|---:|
| simboli delle 300 nazioni della campagna nel registro | **328** |
| — storici e ricostruzioni storiche | 170 |
| — emblemi originali AETERNUM | 158 |
| decisioni del proprietario registrate | **328**, una per simbolo |
| decisioni doppie | 0 |
| decisioni su simboli inesistenti | 0 |

Il registro ha in tutto 329 immagini. La 329ª è di `grande_perm`, un'entità del dataset storico che non è una nazione
della campagna: non fa parte dell'inventario e non è stata toccata.

## 3. Che cosa significa l'approvazione

**È un'accettazione d'uso, non una verifica storica.**

| Aspetto | Dopo la decisione |
|---|---|
| uso nel gioco | **approvato** per tutti i 328 (`usage_approval: approved`, `authority: project_owner`, `scope: in_game_use`) |
| autenticità storica | **invariata**: 0 simboli verificati storicamente; stato storico, classe e stato di revisione dei simboli storici come prima |
| revisione storica umana | **ancora da fare** per tutti: `human_review` dei simboli storici resta `pending_review` |
| fonti, datazioni, autori, istituzioni, segnature, attribuzioni | invariati (verificato: a parte il nuovo blocco d'uso, i dati dei 170 simboli storici sono identici a prima) |
| classi documentarie | invariate: A 4, B 54, C 22, D 90, O 158 |
| emblemi originali | approvati come emblemi del gioco; restano `ai_original`, classe O, `NON_VERIFICATO`, senza fonte storica; nel gioco «Emblema originale AETERNUM · non storico · accettato per l'uso nel gioco» |
| simboli storici nel gioco | «… · accettato per il gioco, certezza … — verifica storica da fare» |

**Come è registrata** (schema esteso in modo retrocompatibile):
- `data/heraldry/human_review.json`: 328 decisioni con `scope: "in_game_use"`, `authority: "project_owner"`,
  `reviewer: "project_owner"`, `date: "2026-12-02"`, nota «Accettato dal proprietario per l'utilizzo in AETERNUM
  nell'ambito della revisione complessiva della Priorità 2». Scritte da `scripts/heraldry/owner_acceptance.js`
  (idempotente; `--check` verifica una decisione per simbolo).
- Le decisioni senza `scope` restano la **revisione storica**: solo `person:` o `github:`, e solo esse portano a
  «verificato storicamente».
- `build.js` registra l'accettazione in `symbol.usage_approval` e non tocca stato, stato storico, classe, fonti né dubbi.
- `aeternum_heraldry check` rifiuta un'accettazione senza ambito, data o autorità (`heraldry.usage`) e la conta nel
  riepilogo («accepted for use in the game 328»).

## 4. Riserve mantenute

Non risolte da questa decisione, e ancora presenti nel registro e nei rapporti:

| Riserva | Stato |
|---|---|
| 16 segnalazioni esaminate nel controllo delle assegnazioni (13 di periodo, 3 di identificativo) | presenti: `anomaly_candidates.json` ha gli stessi 175 candidati di prima (A 3, B 13, C 69, D 4, G 86) |
| 7 dubbi di periodo: Kastrioti, Tlaxcala, Triplice Alleanza, Qara Qoyunlu, Palatinato, Danimarca, Scozia | presenti nel periodo di ogni simbolo e in `PHASE_P2_ASSIGNMENT_FIXES.md` |
| 3 avvertenze del controllo: Austria / Austria anteriore, Bisanzio / Morea, Wikidata di Kalmar | presenti (`0 errors, 3 warnings`) |
| 158 nazioni senza simbolo storico | invariato |
| revisione storica umana | da fare per tutti i 328 |

## 5. Licenze: decisione separata, non presa

- **158 emblemi originali**: `license_status` comincia con `pending_owner_decision`. Nessuna CC0, pubblico dominio o
  altra licenza assegnata. Non sono dichiarati liberamente distribuibili.
- **3 disegni Figma AI** (Norvegia, Slesia, Austria interna): resta la revisione legale prima di una distribuzione
  commerciale.
- **170 simboli storici**: licenze invariate.

## 6. Controlli tecnici

| Controllo | Risultato |
|---|---|
| `owner_acceptance.js --check` | 328 simboli, 328 decisioni, 0 mancanti, 0 doppie, 0 su simboli inesistenti |
| `aeternum_heraldry check --report` | 0 errori, 3 avvertenze già note; 328 accettati per l'uso, 0 verificati |
| `build.js --offline --check` (pipeline offline) | file identici |
| test (CI e Release) | vedi `PHASE_P2R_REPORT.md` |
