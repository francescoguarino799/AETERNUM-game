# Fase 2.6 — Province & Territorial UI: piano

Dopo [PHASE_2_6_AUDIT.md](PHASE_2_6_AUDIT.md). Misure «prima»: `artifacts/phase-2.6/bench/before_release.log`; immagini
«prima»: `artifacts/phase-2.6/screens/before/`.

## Ordine di lavoro

1. **Modello** `game::ProvinceView` (`src/game/province_view.{hpp,cpp}`, puro, testato): intestazione (nome, titolare,
   controllore, occupazione, capitale, continente), Territorio (popoli, rivendicazioni, autorità locale, attribuzione e
   affidabilità, superficie, cultura/religione/popolazione solo se il dato c'è), Economia (sviluppo, entrate del mese
   della provincia da `sim::province_income`, rifornimento, costiera), Situazione militare (eserciti presenti,
   occupazione e assedio in corso, piazzaforte), Geografia (terreno, quote e copertura dall'ambiente, mari costieri,
   confinanti con titolare/controllore/occupazione). Le righe del tooltip vengono dallo stesso modello.
2. **Pannello della provincia** sui componenti: `ui::side_panel` al bordo sinistro, tra la colonna e la minimappa;
   stemma del titolare, sezioni con icone, confinanti cliccabili (selezione e vista sulla provincia), «Apri lo Stato»,
   chiusura e Esc; tooltip sulle righe che hanno una spiegazione; Tab e Invio.
3. **Selezione**: clic → pannello della provincia; clic sul mare o fuori: deselezione; il pannello della nazione resta
   come prima (aperto, segue lo Stato; chiuso, non si apre). Registro, esercito e guerra a sinistra: un pannello alla
   volta.
4. **Renderer**: contorno sottile delle confinanti; selezione d'oro sulle province del proprio Stato; confini
   provinciali spegnibili. Menu «Livelli» nella minimappa: confini delle province (P), occupazioni (O), stemmi (C),
   fiumi (R).
5. **Tooltip** della provincia anche sulla mappa fisica, dal modello, compatto.
6. **Scala unica**: `hud_.scale` = scala dell'interfaccia; registro, esercito, guerra, legende, aiuto passano da
   `pixel_scale_` a `hud_.scale`.
7. Test unitari e d'integrazione, misure, immagini (14 viste del brief, 6 risoluzioni, scale 85–200 %), build pulite e
   suite CI e Release, rapporto.

## Fuori ambito

Nessuna modifica a `src/sim`, alle regole o ai dati. Nessuna mappa culturale o della popolazione (dati assenti).
HYDE 3.3 non usato (licenza da rileggere). Nessuna nuova dipendenza.
