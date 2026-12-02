# Fase 2.12 — piano

Ordine seguito, e vincoli:
- nessun commit né cambio di ramo;
- nessuna modifica a `src/sim/` né ai salvataggi;
- nessuna dipendenza nuova;
- nessuna immagine generata né di licenza incerta;
- nessuna approvazione simulata.

1. **Audit**: stato git, numeri della 2.11 riletti dal repository ([PHASE_2_12_AUDIT.md](PHASE_2_12_AUDIT.md)).
2. **Archivi** ([PHASE_2_12_HERALDRY_RESEARCH.md](PHASE_2_12_HERALDRY_RESEARCH.md)): e-codices AG 2760 per l'Ungheria,
   BSB Cgm 145 (Grünenberg), Library of Congress, British Library Harley 5860, Europeana, Metropolitan Museum. I diritti
   sono letti oggetto per oggetto e ogni risposta è conservata in `artifacts/phase-2.12/sources/`.
3. **Provenienza d'archivio nel registro**:
   - campi istituzione, segnatura, posizione, manifesto IIIF, nota sui diritti, conversione;
   - controlli in `aeternum_heraldry check`;
   - ritaglio riproducibile da IIIF (`archive_cutout.js` più il comando `decode`);
   - riga «Fonte» nel pannello.
4. **Schede dei gruppi 01 e 02**: tutti i campi richiesti; proposte dell'assistente in
   `data/heraldry/review_proposals.json`, separate dalle decisioni umane; `review.html`, fogli di confronto, file delle
   decisioni da compilare ([PHASE_2_12_HUMAN_REVIEW.md](PHASE_2_12_HUMAN_REVIEW.md)).
5. **Espansione** degli Stati senza simbolo, Europa prima. Solo con fonte d'epoca o ricostruzione documentata, senza
   forzare l'araldica occidentale dove non c'era.
6. **Prestazioni** ([PHASE_2_12_PERFORMANCE.md](PHASE_2_12_PERFORMANCE.md)):
   - profilo per componenti della scheda Guerra e della barra;
   - riduzioni nel livello di gioco a parità di contenuto, verificate da `card check`;
   - tre giri contro una baseline riprodotta nella stessa sessione (il binario di partenza della 2.12).
7. **GPU e densità 2**: verifica della disponibilità.
8. **Verifiche**:
   - controllo visivo a 4 dimensioni e a schermo intero;
   - suite CI e Release;
   - regressioni 2.3–2.11 sulla versione finale.
9. **Documenti** e rapporto ([PHASE_2_12_REPORT.md](PHASE_2_12_REPORT.md)).
