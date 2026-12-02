# Fase 2.7 — piano

Dopo [PHASE_2_7_AUDIT.md](PHASE_2_7_AUDIT.md).

1. **Parità del pannello a componenti** (`draw_state_card_ui`): immagine del territorio e didascalia del simbolo;
   Panoramica con la corte della simulazione (sovrano, erede, governo) o il record dello scenario; fatti principali con
   icone Lucide, tesoro, esercito e guerre; riquadro della descrizione; relazioni come stemmi cliccabili che aprono lo
   Stato; azioni prima delle righe; «Descrizione» come paragrafo; conferma modale (`ui::confirm`) per le azioni
   irreversibili (dichiarazione di guerra, fuga della corte, devastazioni).
2. **Predefinito e rimozione**: il pannello a componenti sempre; tolti `draw_state_card`, `state_card_click`, i
   rettangoli di clic nativi, `card_scroll_`, `options.ui_components` e `--ui-components`, lo script `ui components`
   (ora rifiutato con un messaggio).
3. **Scheda «Provincia» tolta**: niente `add_province_tab` nel pannello dello Stato (funzione rimossa, i suoi test
   coperti da `test_province_view.cpp`); righe della mappa tematica e grafico evolutivo con i tre intervalli spostati
   nel pannello della provincia; `select_at` non chiede più quella scheda; una provincia senza Stato non apre il
   pannello della nazione.
4. **Pannelli di sviluppo sulla scala unica**: F3, legende di revisione, diagnostica e mari passano a `hud_.scale`;
   restano dietro `--debug`. L'editor resta con la sua scala (strumento a parte), documentato.
5. **Schermo intero**: comando `exit` e `window status`; prova con finestra visibile; documentazione del difetto del
   banco di prova. Densità: test geometrici fino a 2,0; nessuno schermo a densità 2 disponibile.
6. **Dati**: [PHASE_2_7_DATA_SOURCES.md](PHASE_2_7_DATA_SOURCES.md) — HYDE e fonti di popolazione, cultura, religione.
7. **Memoria**: misure ripetute delle scene della 2.6 e passo per passo (pannello della nazione, schede, province,
   apertura e chiusura ripetute).
8. Test, integrazione, regressioni 2.3–2.6, immagini (15 viste del brief), build pulite, rapporto.
