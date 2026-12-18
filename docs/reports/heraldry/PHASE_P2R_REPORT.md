# P2-R — Rapporto

**Esito: accettazione complessiva dei 328 simboli per l'utilizzo nel gioco, registrata.** Le questioni storiche e di
licenza restano aperte come riserve (sezione 4). Dettagli della decisione in `PHASE_P2R_OWNER_ACCEPTANCE.md`.

## 1. Risultato

| Indicatore | Risultato |
|---|---:|
| Nazioni con emblema | 300 |
| Simboli accettati per l'utilizzo nel gioco | **328** |
| Originali AETERNUM accettati | 158 |
| Simboli storici accettati per l'utilizzo | 170 |
| Decisioni del proprietario registrate | 328 |
| Simboli storicamente certificati automaticamente | **0** |
| Dubbi storici cancellati | **0** |
| Licenze assegnate senza autorizzazione | **0** |

## 2. File

**Nuovo:** `scripts/heraldry/owner_acceptance.js` (scrive e controlla le 328 decisioni).

**Modificati:**

| File | Modifica |
|---|---|
| `data/heraldry/human_review.json` | 328 decisioni `scope: in_game_use`, `authority/reviewer: project_owner` |
| `scripts/heraldry/build.js` | separa accettazione d'uso e revisione storica; `symbol.usage_approval`; licenza degli originali `pending_owner_decision` |
| `scripts/heraldry/review_inventory.js`, `p2_inventory.js`, `p2_review_page.js` | conteggi d'uso separati dalla revisione storica; la pagina mostra l'accettazione e la esporta |
| `src/heraldry/heraldry.{hpp,cpp}`, `main.cpp` | campo `usage`, controllo `heraldry.usage`, conteggio nel riepilogo |
| `src/game/emblems.cpp` | dicitura «accettato per il gioco — verifica storica da fare» e riga «Uso nel gioco» |
| `tests/test_heraldry.cpp`, `tests/test_heraldry_symbols.cpp` | 2 test nuovi; 2 adeguati (la dicitura; le decisioni d'uso del proprietario distinte da quelle storiche, che restano solo di una persona) |
| dati generati | `data/heraldry/{heraldry.json, report.*, inventory.*, review_inventory.*, flag_inventory.*}` |
| `ROADMAP.md` | una riga |

Nessun asset grafico modificato, nessun simbolo sostituito o eliminato. `src/sim/`, regole e salvataggi non toccati.

## 3. Verifiche

| Verifica | Risultato |
|---|---|
| decisioni: 328, una per simbolo, nessuna su simboli inesistenti | sì (`owner_acceptance.js --check`) |
| originali: classe O, `ai_original`, `NON_VERIFICATO`, nessuna fonte storica | sì (test e inventario) |
| storici: fonti, date, autori, classi invariati | sì: a parte `usage_approval`, i dati sono identici a prima |
| dubbi e segnalazioni: 175 candidati di anomalia (A 3, B 13, C 69, D 4, G 86) | invariati |
| licenze | nessuna nuova; originali `pending_owner_decision` |
| `aeternum_heraldry check --report` | 0 errori, 3 avvertenze già note |
| pipeline offline (`build.js --offline --check`) | file identici |
| test CI | 1505: 1504 passati, 1 saltato |
| test Release | 1505: 1504 passati, 1 saltato |
| viste del gioco a 1920×1080 (`p2_views`) | exit 0; 300 emblemi caricati su 300; scheda «Simbolo» con la riga «Uso nel gioco» |
| pagina di revisione | aggiornata, mostra l'accettazione e la distinzione storico/originale |

## 4. Riserve (non risolte da questa decisione)

1. **Revisione storica**: nessun simbolo è verificato storicamente; resta da fare per i 170 storici.
2. **Dubbi**: 7 dubbi di periodo, 16 segnalazioni esaminate, 3 avvertenze del controllo, 90 simboli di classe D.
3. **Copertura storica**: 158 nazioni senza simbolo storico.
4. **Licenze**: licenza dei 158 originali da decidere; revisione legale dei 3 disegni Figma AI.

## 5. Git

Branch `main`, nessun commit né push in questa fase (le modifiche sono locali).
