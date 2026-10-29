# Roadmap

Ogni milestone è una funzionalità verticale completa: dati, regole documentate,
simulazione, interfaccia, salvataggio e test. Una meccanica entra nel gioco
solo quando funziona davvero.

## Milestone 1 — Prototipo eseguibile ✅ (0.1.0)

Mappa politica ridotta, province selezionabili, nazioni, pannello provincia,
calendario e controllo del tempo, bilancio mensile, salvataggio rapido, test.

## Milestone 2 — Eserciti e movimento (consigliata)

Obiettivo: dare uno scopo a manodopera e tesoro e usare il grafo delle adiacenze.

Criteri di accettazione proposti:

- reclutamento di reggimenti con costo in ducati e manodopera (formule in `formulas.md`);
- manodopera nazionale che si rigenera ogni mese dalle province;
- mantenimento mensile degli eserciti nel bilancio;
- ordine di movimento tra province adiacenti, con durata in giorni dipendente dal terreno
  (il terreno smette di essere solo descrittivo);
- rappresentazione degli eserciti sulla mappa e pannello dell'esercito;
- eserciti inclusi nei salvataggi (formato versione 2 con migrazione dalla 1);
- test su costi, rigenerazione, pathfinding e durata del movimento.

## Milestone successive (ordine indicativo)

3. **Guerra di base** — dichiarazione, battaglie, assedi, occupazione, pace e cessione di province.
4. **Diplomazia** — relazioni, alleanze, rivalità, trattati; prime decisioni della IA.
5. **IA** — valutazione delle azioni con le stesse regole del giocatore.
6. **Stabilità interna** — stabilità, legittimità, autonomia, rivolte; conseguenze del debito.
7. **Mare** — zone marittime, flotte, rotte, adiacenze attraverso gli stretti.
8. **Commercio** — nodi e flussi commerciali.
9. **Tecnologia, istituzioni e riforme.**
10. **Religione e cultura** come meccaniche.
11. **Esplorazione e colonizzazione** — richiede una mappa molto più ampia.
12. **Eventi** — sistema di eventi storici ed emergenti definiti nei dati.
13. **Modding** — caricamento di mod da `user://mods`, scelta dello scenario, API documentata.

## Debito tecnico da affrontare prima delle mappe grandi

- indice spaziale e geometria in cache (`architecture.md`, "Prestazioni");
- rendering con mesh e shader invece di un unico `_draw()`;
- `gdlint` reso bloccante in CI dopo la prima pulizia.
