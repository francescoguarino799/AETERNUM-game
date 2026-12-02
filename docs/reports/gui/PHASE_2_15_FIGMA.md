# Fase 2.15 — Figma

## 1. Che cosa chiedeva la fase

Un file «AETERNUM — ART DIRECTION 2.15» con le decisioni di questa fase: palette, cornici, tipografia, icone, prima e
dopo.

## 2. Che cosa è successo

**Figma non è stato modificato in questa fase.** Due ragioni, verificate:
- l'account ha il piano Starter con un posto **View** (già documentato nella 2.12.2);
- il server MCP di Figma ha raggiunto il **limite di chiamate**: `create_session` è riuscito, la prima lettura
  (`get_metadata`) è stata rifiutata per il limite (verificato di nuovo il 2026-12-01).

Dopo il rifiuto non sono state fatte altre chiamate. Nessun file è stato creato e nessuna pagina disegnata, e questo
documento non dice il contrario.

## 3. Che cosa c'è al suo posto

Una specifica locale in `artifacts/phase-2.15/figma/`:

| File | Contenuto |
|---|---|
| `frame_rule_spec.svg` | la regola delle cornici: pannello con un filo d'oro, finestra con l'ornamento; colori e raggi dai token |
| `README.md` | come ricostruire il file Figma quando l'accesso ci sarà |

La fonte di verità resta il codice e `assets/ui/theme/tokens.json`. Il file Figma, se verrà fatto, deve **copiare** questi
valori, non proporne di nuovi.

## 4. Il file dello studio araldico (2.12.2)

«AETERNUM — HERALDRY STUDIO» non è stato aperto né cambiato. I tre stemmi generati lì restano come sono
(`PHASE_2_15_HERALDRY_FLAGS.md`).
