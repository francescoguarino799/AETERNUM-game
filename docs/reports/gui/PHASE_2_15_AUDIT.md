# Fase 2.15 — Audit visivo globale

Fatto sulle schermate reali del gioco (`artifacts/phase-2.15/screens/before`, poi `after`), sui candidati della 2.14
(`artifacts/phase-2.14/art_direction_candidates.md`), sull'inventario delle icone, sui dati araldici e sulla misura dei
suoni. Ogni elemento ha una decisione:

| Decisione | Significato |
|---|---|
| **KEEP** | resta com'è, con il perché |
| **REFINE** | stesso elemento, ritoccato |
| **REMOVE** | tolto |
| **REPLACE** | sostituito da un altro elemento esistente |
| **REBUILD** | ricostruita la regola che lo produce |

Gravità come nella 2.14:
- **alta**: impedisce di leggere o di agire;
- **media**: un'incoerenza che si nota;
- **bassa**: una rifinitura.

| Id | Area | Elemento | Problema | Gravità | Decisione | Stato | Dettaglio |
|---|---|---|---|---|---|---|---|
| G01 | Carta | Città assediata in 3D | a zoom continentale copre diverse province | alta | REBUILD (solo da vicino) | corretto | CARTOGRAPHY C01 |
| G02 | Interfaccia | Ornamento su ogni pannello (A08) | unico ornamento del gioco, ripetuto fino a quattro volte per schermata | media | REFINE (filo sui pannelli, ornamento sulle finestre) | corretto | UI_REFINEMENT U01 |
| G03 | Audio | Sei suoni con la coda tagliata | il suono si chiude prima di spegnersi | media | REFINE | corretto | AUDIO |
| G04 | Audio | Due colpi di legno corti | finivano a circa −24 dB | bassa | REFINE | corretto | AUDIO |
| G05 | Icone | `history` per «Continua» e per la mappa dell'evoluzione | stesso glifo, due significati | bassa | REPLACE (`play`) | corretto | ICONOGRAPHY |
| G06 | Carta | Città assediata da vicino | copre il nome della sua provincia | media | REFINE | **aperto** | CARTOGRAPHY C01b |
| G07 | Carta | Miniature a zoom mondiale | dense, coprono nomi | media | REFINE | **aperto** | CARTOGRAPHY C04 |
| G08 | Carta | Bandiere sulla mappa politica | qualcuna copre un'etichetta | bassa | KEEP per ora | aperto | CARTOGRAPHY C05 |
| G09 | Carta | Rosa dei venti, nomi in IM FELL, confini, fiumi | — | — | KEEP | — | CARTOGRAPHY C02, C03, C08 |
| G10 | Carta | Legenda dell'economia con classi a 0 | sembra un errore | — | KEEP (scala fissa) | — | CARTOGRAPHY C06 |
| G11 | Interfaccia | Menu principale (A03) | composizione prevedibile | — | KEEP | — | UI_REFINEMENT |
| G12 | Interfaccia | «Consigliati» in riquadri (A05) | riquadri tutti uguali | bassa | KEEP, rinviato | aperto | UI_REFINEMENT |
| G13 | Interfaccia | Interruttori (A06) | linguaggio da app | — | KEEP | — | UI_REFINEMENT |
| G14 | Interfaccia | Barra della mappa nella selezione (A09) | solo testo | — | KEEP | — | ICONOGRAPHY |
| G15 | Interfaccia | Anteprime dei salvataggi (A10) | cornice semplice | — | KEEP | — | UI_REFINEMENT |
| G16 | Araldica | Insegna provvisoria su 158 nazioni (A04) | ripetuta | — | KEEP (onestà sulle fonti) | — | HERALDRY_FLAGS |
| G17 | Araldica | Tre stemmi AI di Figma (A07) | generati, non rivisti da una persona | media | KEEP, dichiarati | aperto | HERALDRY_FLAGS |
| G18 | Audio | Suoni sintetizzati (A01), nessuna musica (A02) | non sono registrazioni | — | KEEP per ora | aperto | AUDIO |
| G19 | Icone | Otto glifi condivisi in contesti separati | — | — | KEEP | — | ICONOGRAPHY |
| G20 | Interfaccia | «0 fps» nell'aiuto nelle schermate nascoste | da capire | bassa | — | aperto | VISUAL_QA |
| G21 | Testi | V14, V15, V16 della 2.14 | — | bassa | invariati | aperti | PHASE_2_14_VISUAL_AUDIT |

**REMOVE.** Nessun elemento è stato tolto. Gli elementi candidati (insegna provvisoria, icona non usata, «Consigliati»)
hanno una funzione, scritta nella riga.

## Lettura

L'aspetto «generico» delle fasi precedenti veniva soprattutto da due cose:
- lo stesso ornamento ovunque;
- un disegno 3D fuori scala sulla carta.

Le due cose sono corrette. Il resto è un linguaggio sobrio, già coerente, che questa fase scrive come regola
(`PHASE_2_15_ART_DIRECTION.md`) invece di cambiarlo.
