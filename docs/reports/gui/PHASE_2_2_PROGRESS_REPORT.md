# AETERNUM — Fase 2.2: rapporto di avanzamento

**Stato complessivo: IN CORSO — specifica preliminare documentata; implementazione e verifiche sul motore bloccate dalla mancanza dei sorgenti nel repository collegato.**

## 1. Contesto

La fase 2.2 è stata autorizzata dopo il completamento della 2.1 con riserva. Le decisioni approvate comprendono: design system prima del redesign; sottofase 2.2b dedicata alla fondazione dei componenti; servizio messaggi anticipato alla 2.5; menu pausa nella 2.3; scelta font e scala globale nella 2.2; predisposizione della localizzazione italiana e inglese.

## 2. Lavoro documentale completato

- Specifica dei token visivi partendo dalla palette approvata.
- Scala tipografica a sette corpi e raccomandazione Source Sans 3 come candidato principale, IBM Plex Sans come candidato A/B, IM FELL mantenuto per titoli e nomi storici.
- Regole preliminari di griglia, spaziatura, dimensioni controlli e responsive design.
- Definizione del fattore di scala unico: densità display × preferenza utente.
- Contratti funzionali dei componenti fondamentali.
- Piano di confronto tra renderer nativo e RmlUi.
- Architettura di localizzazione per `it` ed `en`.
- Shortlist iniziale open source e registro licenze.

## 3. Verifiche di licenza svolte

Le pagine ufficiali consultate indicano: Source Sans 3 con SIL OFL 1.1; IBM Plex con SIL OFL 1.1; Lucide con ISC; RmlUi con MIT; Game-icons.net con CC BY 3.0 (alcune icone possono essere Public Domain); asset Kenney CC0; asset Poly Haven CC0; Natural Earth Public Domain. La licenza definitiva va comunque archiviata con la specifica versione/asset importata.

## 4. Stato del repository GitHub

Repository: `francescoguarino799/AETERNUM-game`.

La connessione GitHub è stata verificata con permessi di lettura e scrittura. Al momento del controllo, la struttura esposta dal branch `main` contiene solo la cartella `docs/` e i due documenti della Fase 2.2; non sono presenti i sorgenti C++, `CMakeLists.txt`, asset del gioco, build o suite di test.

I due documenti sono stati aggiunti a `main` con due commit dedicati. È stato creato il branch `phase-2.2-design-system` a partire da `main` per proseguire il lavoro tecnico senza ulteriori commit documentali su `main`.

## 5. Lavoro non eseguito

Non è stato possibile:
- avviare il gioco o acquisire schermate del codice attuale;
- chiudere le voci DV dell'audit 2.1;
- compilare un prototipo nativo o RmlUi;
- misurare frame-time, memoria o costo d'integrazione;
- verificare i font nel renderer AETERNUM e la copertura dei glifi reali;
- provare scala e layout alle risoluzioni 1280×720, 1600×900, 1920×1080, 2560×1440 e DPI Windows 150%;
- modificare `style.hpp`, migrare i colori o integrare asset;
- eseguire i 50 test UI o la suite CI/Release.

Non vengono dichiarati test, build, screenshot o prestazioni che non siano stati materialmente eseguiti.

## 6. Blocco e condizione di ripresa

Per completare la fase sul codice occorre ripristinare nel repository remoto la sorgente attuale del progetto, oppure rendere disponibile un archivio completo e aggiornato. È necessario almeno avere `src/`, `assets/`, `data/`, `tests/`, file di build e configurazione, oltre alle licenze già presenti.

Una volta disponibile il codice, riprendere in quest'ordine:
1. audit di stato e build iniziale senza modifiche;
2. sessione screenshot a quattro risoluzioni e DPI 150%;
3. prototipo comparativo nativo/RmlUi;
4. test font e localizzazione it/en;
5. decision record architetturale finale;
6. aggiornamento dei criteri di accettazione e rapporto conclusivo.

## 7. Verdetto

**La parte di analisi e specifica della 2.2 è preparata. La Fase 2.2 non è completata.** Il prossimo passaggio deve essere eseguito contro il sorgente reale. La 2.2b e la 2.3 non sono state avviate.
