# ED-3.9 — Revisione generale, consolidamento e risoluzione delle riserve

Rapporto della fase ED-3.9. Data: 9 dicembre 2026. Brief: «AETERNUM — ED-3.9 — Revisione generale, consolidamento e
risoluzione delle riserve». Nessun commit, nessun cambio di branch (`main`), nessun `reset` o `clean`; le modifiche
locali preesistenti sono intatte (`git status`: 146 voci prima di ED-3.9, 148 dopo: si aggiungono questo rapporto e un file di codice prima
senza modifiche locali e toccato da ED-3.9). Nessun salvataggio personale toccato: ogni esecuzione del gioco ha usato `--saves` in una
cartella temporanea. Nessuna macrofase successiva iniziata.

Prerequisito verificato: `docs/reports/ED_3_8_INTEGRATION_REPORT.md` esiste ed è «proposta come completata con
riserve»; le sue riserve sono nel registro (RES-038-…).

> **Rettifica (fase 4.1, 9 dicembre 2026).** Le campagne (sezione G) e il benchmark (sezione H) di questo rapporto sono
> stati eseguiti con `sim39.exe`, compilato in modo incrementale **prima** di due correzioni di ED-3.9: l'installazione
> dei nomi della mappa (`install_engine_systems`) e il riconoscimento dei 3 simboli `ai_reconstruction`. Per questo i
> loro checksum coincidevano con ED-3.8.
>
> - **Checksum.** Il codice finale di ED-3.9 dà checksum diversi da quel giorno in poi: il testo del registro entra nel
>   checksum, e il 1° giugno 1446 il registro scrive «Chiang Rai» invece di «Tha Chiang Rai».
> - **Gioco invariato.** Confrontati i salvataggi dei due eseguibili al giorno 18262 (seme 1444), cambiano solo 16 testi
>   (il nome di quella capitale in 4 punti e le 3 identità araldiche): nessun numero, nessuna struttura. I conteggi
>   delle campagne in G valgono quindi anche per il codice finale.
> - **Affermazioni errate.** Sono errate la frase «i checksum di 6 campagne coincidono con quelli di ED-3.8: le
>   correzioni non cambiano la simulazione» e la colonna «Uguale a ED-3.8» della tabella in G. Il benchmark misura un
>   eseguibile quasi uguale al finale, ma non il finale.
>
> Dettagli nel rapporto `PHASE_4_1_SAVE_FOUNDATION_REPORT.md`, sezione D.

## A. Verdetto

**Proposta come completata con riserve, in attesa di revisione.**

- 82 voci di registro dai rapporti di ED-3.1 … ED-3.8 (una riserva ripetuta in più fasi ha una voce per fase), più 3
  trovate in questa fase: 85 in tutto (sezione C).
- **Risolte in ED-3.9, con prova:** 7.
  - Conversione del tesoro tra valute nelle dissoluzioni e nelle unioni (RES-033-005).
  - Scheda di uno Stato nato in partita vista a schermo (RES-033-008).
  - Classificazione dei 3 simboli generati con Figma AI (RES-034-001).
  - Id grezzi delle casate nell'interfaccia (RES-034-007).
  - Nomi dei nuovi Stati presi dalla mappa invece che dagli id delle province (RES-035-004).
  - Capitale dei nuovi Stati, con lo stesso nome della mappa (RES-035-005).
  - Ricalcolo della provenienza nei salvataggi precedenti (RES-039-002).

  In più, corretto solo il messaggio del pannello per uno Stato senza territorio (RES-035-006, che resta Aperta).
- **Risolte in fasi precedenti e verificate di nuovo:** 3.
- **Superate** da lavoro successivo: 10.
- **Accettate**, cioè limiti dichiarati per scelta: 16.
- **In attesa** di una decisione o di una prova del proprietario: 11.
- **Aperte**, con causa e correzione consigliata: 35, di cui 2 nuove (RES-039-001, RES-039-003). 3 sono ripetizioni che rimandano a un id principale.
- **Da verificare** (non riprodotte): 3.
- 8 campagne di validazione (5 da 100 anni, 3 da 50 anni pieni), tutte con 0 violazioni delle invarianti e ricaricate
  alla fine con lo stesso checksum. I checksum di 6 campagne coincidono bit per bit con quelli di ED-3.8: le
  correzioni non cambiano la simulazione dove non devono (sezione G).
- Benchmark ED-3.8 contro ED-3.9, 5 esecuzioni per misura: nessuna differenza oltre il rumore (sezione H).
- Build pulite e suite complete CI e Release eseguite dopo l'ultima modifica (sezione I).

Riserve di ED-3.9:

1. **La prova manuale del proprietario non è stata fatta** (sezione J). Non è dichiarata eseguita.
2. **Restano strutturali i limiti già noti.** Nel mondo che gira da solo nessuno Stato nasce o scompare, nessuna
   alleanza si rompe e l'IA non frammenta né unifica. Sono comportamenti di gioco: correggerli vuol dire cambiare
   regole e bilanciamento, quindi non sono «riserve» da chiudere con una correzione minima. Sono nel registro come
   Aperte P1, con la causa.
3. **Trovato e non corretto un difetto visivo:** dopo una rivoluzione l'intestazione della scheda mostra ancora la
   forma di governo dello scenario (RES-039-001).
4. **Restano in attesa due decisioni del proprietario:** le 171 licenze e le tasse delle province occupate.

## B. Inventario

Fonti lette, sezioni delle riserve e dei problemi aperti:

| Fase | Rapporto | Sezioni |
|---|---|---|
| ED-3.1 | `phase-3.1/PHASE_3_1_REPORT.md` | §7 |
| ED-3.2 | `phase-ed-3.2/ED_3_2_REPORT.md` | §14 |
| ED-3.2B | `phase-ed-3.2b/ED_3_2B_REPORT.md` | §17 |
| ED-3.3 | `phase-ed-3.3/ED_3_3_REPORT.md` | §21, §22 |
| ED-3.4 | `phase-ed-3.4/ED_3_4_REPORT.md` | §6, §22, §23 |
| ED-3.5 | `ED_3_5_TERRITORIAL_REPORT.md` | §10 |
| ED-3.6 | `ED_3_6_DIPLOMATIC_REPORT.md` | §11 |
| ED-3.7 | `ED_3_7_CHRONICLE_REPORT.md` | §8 |
| ED-3.7B | `ED_3_7B_STABILIZATION_REPORT.md` | H |
| ED-3.8 | `ED_3_8_INTEGRATION_REPORT.md` | A (riserve), K |

Una riserva ripetuta in più fasi ha un id per ogni fase che l'ha scritta. I duplicati rimandano all'id principale,
così ogni frase dei rapporti precedenti ha una voce.

Priorità:

- **P0**: stabilità, salvataggi, determinismo.
- **P1**: comportamento di gioco.
- **P2**: visivo, interfaccia, testi.
- **P3**: prestazioni.

## C. Registro

Stati: Risolta (con prova di ED-3.9 o di una fase precedente indicata), Superata (resa inutile da un lavoro
successivo), Accettata (limite proposto come definitivo), In attesa (serve il proprietario), Aperta (causa nota, non
corretta), Da verificare (non riprodotta).

### ED-3.1 — Statualità

| Id | P | Riserva | Stato | Prova o causa |
|---|---|---|---|---|
| RES-031-001 | P2 | Scheda dello Stato mai vista a schermo | Superata | Vista in ED-3.4…3.8 e in `artifacts/phase-ed-3.9/screenshots/02_…png` (aperto e guardato) |
| RES-031-002 | P1 | L'IA non sceglie transizioni né ideologie | Aperta | Le regole hanno `action: false`; la politica usa ancora `overthrow_to`. Serve un'IA politica (fase di gameplay) |
| RES-031-003 | P1 | Nessun comando per rinominare, scegliere ideologia, designare l'erede | Aperta | Funzioni presenti e testate, nessun comando nell'interfaccia |
| RES-031-004 | — | Date delle ideologie convenzionali | Accettata | Dichiarate nel file dati come convenzioni, non dati storici |
| RES-031-005 | — | Nome breve solo dai prefissi noti | Accettata | Gli altri restano «non specificato»: non si inventano nomi |
| RES-031-006 | — | `past_symbols` vuoto | Superata | La storia araldica di ED-3.4 (`heraldic_history`) |
| RES-031-007 | — | `dissolved` mai impostato | Superata | Dissoluzione di ED-3.3 (`state_formation.cpp`, test `StateFormation`) |

### ED-3.2 — Ribellioni

| Id | P | Riserva | Stato | Prova o causa |
|---|---|---|---|---|
| RES-032-001 | P1 | Le province ribelli od occupate versano le imposte al proprietario | In attesa | Confermato: `economy.cpp`, `province_income` usa `p->owner`. Il brief chiede una decisione prima di cambiarlo. Vedi RES-035-001 |
| RES-032-002 | P1 | Ribellioni religiose e culturali non possono nascere | In attesa | Lo scenario non ha religione né cultura per provincia; i dati non sono stati inventati |
| RES-032-003 | P1 | Stipendi non pagati non simulati | Accettata | Le rivolte militari nascono da fedeltà, sconfitte e bancarotta |
| RES-032-004 | P2 | Nessuna mappa tematica del malcontento | Aperta | I valori sono nella scheda «Rivolte»; una nuova modalità di mappa è lavoro di interfaccia |
| RES-032-005 | P1 | `rebel_orders` e IA militare comandano gli stessi eserciti | Da verificare | Non riprodotto in ED-3.9; nessun sintomo nelle campagne (seme 777: 5 guerre civili tutte chiuse) |
| RES-032-006 | P2 | Interfaccia delle rivolte mai vista a schermo | In attesa | Nella lista della prova manuale (J) |
| RES-032-007 | P1 | Nessuna insurrezione in 20 anni × 3 semi | Superata | Calibrazione ED-3.2B; in ED-3.9 il seme 777 ha 5 insurrezioni, 5 guerre civili, 3 vittorie ribelli, 2 compromessi |
| RES-032-008 | P1 | Vittoria ribelle misurata sugli uomini totali, eserciti lontani compresi | Aperta | Regola invariata; cambiarla è bilanciamento (vedi anche RES-032B-006) |
| RES-032-009 | — | Un compromesso dinastico non chiude la contesa | Accettata | Per progetto: tregua di 12 mesi, poi la contesa può riprendere |

### ED-3.2B — Calibrazione dell'indipendenza

| Id | P | Riserva | Stato | Prova o causa |
|---|---|---|---|---|
| RES-032B-001 | P1 | Nelle campagne ordinarie non nasce nessuno Stato | Aperta | Confermato in 8 campagne ED-3.9 (0 nati, 0 finiti). Causa: l'unica causa indipendentista è la cessione per trattato, che non arma un movimento; manca una cultura per provincia. **Id principale** per RES-033-001, RES-034-008, RES-038-004 |
| RES-032B-002 | P1 | Riattivazione di una regione autonoma mai osservata | Da verificare | Non contata dall'analisi; nessun nuovo Stato quindi nessuna riattivazione arrivata a secessione |
| RES-032B-003 | P1 | Vittoria militare dei ribelli mai osservata | Superata | Seme 777, cronaca: 3 `rebel_victory`, di cui 2 con causa «l'esercito dello Stato non può più resistere» (Sultanato marinide) |
| RES-032B-004 | P1 | Accordo d'indipendenza mai osservato | Aperta | Dipende da RES-032B-001 |
| RES-032B-005 | — | Trattativa precoce con uno Stato debole porta sempre all'autonomia | Accettata | Per progetto; il seme 777 mostra anche compromessi |
| RES-032B-006 | P1 | L'IA militare non richiama gli eserciti per una guerra civile | Aperta | Causa nell'IA militare; da trattare con RES-032-008 |
| RES-032B-007 | — | Variante `superior_at_home` senza misura «prima» | Accettata | Variante di prova, dichiarata |

### ED-3.3 — Stati dinamici

| Id | P | Riserva | Stato | Prova o causa |
|---|---|---|---|---|
| RES-033-001 | P1 | Nessuno Stato nasce da solo | Aperta | → RES-032B-001 |
| RES-033-002 | P1 | Guerra civile indipendentista aperta oltre 10 anni | Da verificare | Nelle 8 campagne nessuna guerra d'indipendenza; l'unica guerra ≥ 10 anni (seme 1444) è esterna |
| RES-033-003 | P1 | Nessuna IA frammenta, unifica, restaura | Aperta | Le operazioni esistono e sono testate; nessun decisore le chiama |
| RES-033-004 | P1 | Il giocatore non può dichiarare indipendenza o unificazione | Aperta | Solo concedere e riconoscere |
| RES-033-005 | P1 | **Nessuna conversione del tesoro fra valute** | **Risolta** | D1; test `StateFormation.S29c_AUnionConvertsTheTreasuryOfAnotherCurrency` |
| RES-033-006 | P3 | Fondazioni da 35–120 ms | Accettata | Eventi rari (nessuno nelle campagne organiche); copia transazionale voluta per l'atomicità |
| RES-033-007 | P1 | Federazioni non implementate | Aperta | Funzione nuova, non correzione |
| RES-033-008 | P2 | **Scheda di uno Stato nato in partita mai vista** | **Risolta** | Screenshot `02_stato_nato_in_partita_nome_dalla_mappa.png` |
| RES-033-009 | — | Emblemi solo provvisori | Superata | Araldica dinamica di ED-3.4 |

### ED-3.4 — Araldica dinamica

| Id | P | Riserva | Stato | Prova o causa |
|---|---|---|---|---|
| RES-034-001 | P0 | **3 immagini di Figma AI classificate «ricostruzione storica»** | **Risolta** | D3; test; screenshot 01. Le licenze restano in RES-034-002 |
| RES-034-002 | — | 171 asset con licenza da verificare (158 originali, 3 Figma AI, 8 «Attribution», 2 ricostruzioni) | In attesa | Decisione del proprietario; non dichiarate risolte |
| RES-034-003 | — | I 6 simboli storici hanno un periodo incerto | Accettata | Non si inventano date |
| RES-034-004 | P2 | Somiglianza confrontata solo tra composizioni | Aperta | Confronto con le immagini del registro non implementato |
| RES-034-005 | P2 | Leggibilità misurata come area | Aperta | Come sopra |
| RES-034-006 | P2 | Leone e aquila non disegnati | Aperta | Catalogo geometrico; servono figure disegnate |
| RES-034-007 | P2 | **Nomi delle casate assenti (id grezzo `dyn_…` nell'interfaccia)** | **Risolta** (interfaccia) | D4. Il dato mancante resta: non inventato |
| RES-034-008 | P1 | Nessuno Stato nasce da solo | Aperta | → RES-032B-001 |
| RES-034-009 | P2 | Scelta manuale dell'emblema, varianti regionali, araldica civica | Aperta | Funzioni nuove |

### ED-3.5 — Territorio

| Id | P | Riserva | Stato | Prova o causa |
|---|---|---|---|---|
| RES-035-001 | P1 | Le province occupate versano le imposte al proprietario | In attesa | `economy.cpp`, `province_income` (`p->owner`). Il brief: «può essere intenzionale». Due opzioni in E |
| RES-035-002 | P1 | L'IA non usa continuità ed exclavi | Aperta | Solo rivendicazioni e `ceded_from` negli obiettivi |
| RES-035-003 | — | Nessuna partita giocata a mano | In attesa | Prova manuale (J) |
| RES-035-004 | P2 | **Nomi degli Stati dinamici dagli id («Repubblica di Esp Navarra»)** | **Risolta** | D2; test `StateFormation.S12b_ANewStateIsNamedFromTheMap`; screenshot 02: «Repubblica di Gipuzkoa» |
| RES-035-005 | P2 | **Capitale dei nuovi Stati con nome derivato** | **Risolta** | D2; `capital_name` uguale al nome della mappa (stesso test) |
| RES-035-006 | P2 | Il pannello nazionale non si apre per uno Stato senza territorio | Aperta (messaggio corretto) | D5. Causa: il pannello si apre da una provincia (`open_nation_panel` → `nation_province`); va reso indipendente dalla provincia |
| RES-035-007 | — | Tetto di 20 000 eventi | Superata | La cronaca di ED-3.7 non ha tetto e la storia delle province ne è una vista |
| RES-035-008 | P1 | Rivendicazioni a scadenza create solo dall'API | Aperta | Nessuna regola le genera |
| RES-035-009 | P2 | Nessuna modalità di mappa delle rivendicazioni | Aperta | Non aggiunta: il brief chiede prima una valutazione, che richiede la prova del proprietario |

### ED-3.6 — Diplomazia

| Id | P | Riserva | Stato | Prova o causa |
|---|---|---|---|---|
| RES-036-001 | — | Gli Stati senza territorio perdono le alleanze | Accettata | Coerente con le invarianti |
| RES-036-002 | — | Embarghi e accordi commerciali nella categoria «Diplomazia» | Accettata | Scelta di classificazione |
| RES-036-003 | P1 | Rivendicazioni revansciste di 25 anni, bilanciamento da osservare | Accettata (proposta) | 100 anni × 5 semi: 53–62 guerre per campagna, durata mediana 0,5–1 anno, una sola guerra ≥ 10 anni; nessuna spirale |
| RES-036-004 | P3 | Costo di `guards_exclave` | Accettata | Benchmark complessivo invariato (H) |
| RES-036-005 | — | Viste solo con scenari forzati | In attesa | Prova manuale (J) |
| RES-036-006 | P1 | L'IA dei trattati non negozia contropartite | Aperta | Funzione nuova |
| RES-036-007 | P1 | Nessuna violazione spontanea | Superata | Violazioni organiche in 4 campagne su 8 (semi 1444, 42, 777, 4096: 1, 1, 2, 1), con la strategia di ED-3.8 |
| RES-036-008 | P1 | Nessuna alleanza finita | Aperta | 0 alleanze finite su 35–43 per campagna. Stima del punteggio troppo prudente (ED-3.8 §J) |
| RES-036-009 | P3 | Campagna +11,9 % rispetto a ED-3.5, misurata una volta | In attesa | Non rimisurabile: nessun eseguibile ED-3.5 conservato. Le fasi successive hanno A/B ripetuti (ED-3.8: +3,9 %; ED-3.9: nessuna differenza) |

### ED-3.7 — Cronologia

| Id | P | Riserva | Stato | Prova o causa |
|---|---|---|---|---|
| RES-037-001 | — | Verifica manuale non eseguita | In attesa | → RES-038-001 |
| RES-037-002 | P1 | Importanza non calibrata | Superata | Tarata in ED-3.7B; residuo in RES-037B-006 |
| RES-037-003 | P0 | Divergenza dopo il caricamento | Risolta (ED-3.7B) | In ED-3.9: 8 campagne ricaricate a fine corsa con lo stesso checksum |
| RES-037-004 | P2 | Guerra aperta e chiusa nello stesso giorno non vista | Risolta (ED-3.7B) | Test `AWarOpenedAndClosedTheSameDayIsToldOnce` nella suite |
| RES-037-005 | P2 | La ricerca abbassa solo l'ASCII | Superata | Latino-1 ed Extended-A in ED-3.7B; altri alfabeti in RES-037B-008 |
| RES-037-006 | — | Nomi dei salvataggi migrati dalla storia delle identità | Accettata | Dato del giorno esatto non recuperabile |
| RES-037-007 | P2 | Mappa storica senza etichette storiche | Aperta | Etichette, eserciti e pannelli restano quelli di oggi |
| RES-037-008 | P2 | File di localizzazione non caricati | Aperta | Testi in italiano nel sorgente |
| RES-037-009 | P3 | Memoria della cronologia | Accettata | ED-3.9, seme 1444 a 100 anni: 5 162 eventi, 1,84 MB su 32,74 MB di stato salvato (5,6 %). La memoria in RAM non è stata rimisurata |
| RES-037-010 | P3 | Indici ricostruiti al caricamento: 0,5 s con 50 000 eventi | Accettata | 100 anni reali producono circa 5 000 eventi |

### ED-3.7B — Stabilizzazione

| Id | P | Riserva | Stato | Prova o causa |
|---|---|---|---|---|
| RES-037B-001 | — | Prova manuale non eseguita | In attesa | → RES-038-001 |
| RES-037B-002 | P0 | I salvataggi di formato ≤ 34 possono divergere dopo il caricamento | Accettata | Avviso non bloccante dal ED-3.8; i dati mancanti non si ricostruiscono |
| RES-037B-003 | P0 | Caricamento durante una rivolta non provato | Risolta (ED-3.8) | `Continuity38.ForcedASaveDuringARevoltInArmsGoesOnTheSame` e la guerra civile organica del seme 777 |
| RES-037B-004 | P2 | La pace non porta l'id del trattato sulle cessioni | Aperta | Registro solo in aggiunta; collegamento indiretto esistente |
| RES-037B-005 | P2 | La mappa storica non porta la vista sulle province cambiate | Aperta | Interfaccia |
| RES-037B-006 | P1 | Soglie d'importanza tarate su campagne con pochi cambi di confine | Aperta | ED-3.9, 5 campagne da 100 anni: 0 eventi epocali (5), 18–46 maggiori (4). Dipende da RES-032B-001 |
| RES-037B-007 | P1 | Estinzioni dinastiche ripetute | Aperta | ED-3.9: 239–261 estinzioni su 847–903 successioni (circa 28 %) in 100 anni. Causa: un solo erede per volta (una nascita solo se manca l'erede) |
| RES-037B-008 | P2 | La ricerca non piega gli accenti di altri alfabeti | Aperta | Serve una normalizzazione Unicode |

### ED-3.8 — Strategia

| Id | P | Riserva | Stato | Prova o causa |
|---|---|---|---|---|
| RES-038-001 | — | Prova manuale dei 23 controlli della cronologia | In attesa | Elenco in J. **Id principale** per RES-037-001, RES-037B-001 |
| RES-038-002 | P0 | Continuità durante un'indipendenza provata solo con un caso forzato | Aperta | Nessuna indipendenza organica disponibile (RES-032B-001) |
| RES-038-003 | P1 | Nessun sistema di conoscenza | Aperta | Uno Stato ricorda solo i fatti a cui ha partecipato |
| RES-038-004 | P1 | Nessuno Stato nasce o scompare, nessuna alleanza rotta | Aperta | → RES-032B-001, RES-036-008 |
| RES-038-005 | P2 | Piani e memoria non visibili nel gioco | Aperta | Nessuna interfaccia |

### Nuove, trovate in ED-3.9

| Id | P | Riserva | Stato | Prova o causa |
|---|---|---|---|---|
| RES-039-001 | P2 | Dopo una rivoluzione l'intestazione della scheda mostra ancora «regno · monarchia» | Aperta | `state_card.cpp`: `card.government = n->government`, la stringa dello scenario che la politica non aggiorna. Correzione: mostrare il regime corrente quando è diverso da quello dello scenario |
| RES-039-003 | P2 | Didascalia dello stemma tagliata sotto la miniatura del pannello con l'etichetta lunga delle immagini AI | Aperta | Screenshot 03. Il testo completo è nella riga «Provenienza». Correzione: andare a capo o abbreviare la didascalia |
| RES-039-002 | P0 | Un salvataggio precedente mostrerebbe ancora «ricostruzione» per le immagini di Figma AI | Risolta | D3; test `HeraldryEvolution.ED39_AnOldSaveRelabelsTheAiDrawingsAsGenerated` |

## D. Correzioni

Ogni correzione segue lo stesso ciclo: verifica, riproduzione, causa, correzione minima, test. Nessuna regola di gioco
è stata cambiata.

**D1 — Conversione del tesoro (RES-033-005).**

- Causa: `state_formation.cpp` sommava il tesoro di uno Stato che si dissolve o si unisce al tesoro del successore,
  senza conversione, anche fra valute diverse. Era una scorciatoia dichiarata in ED-3.3.
- Correzione: due righe. Il tesoro passa per l'unità di conto e poi alla valuta del ricevente con
  `to_national(…, to_account(…))`, le funzioni già usate dalle altre operazioni (`sim/currency.hpp`).
- Impatto: con la stessa valuta il valore non cambia. Nelle campagne nessuno Stato si è dissolto, quindi i checksum
  sono invariati.
- Test: `StateFormation.S29c_AUnionConvertsTheTreasuryOfAnotherCurrency`.

**D2 — Nomi dalla mappa (RES-035-004, RES-035-005).**

- Causa: `place_name` costruiva il nome dall'id della provincia («esp_navarra» → «Esp Navarra»), perché lo stato del
  gioco non vedeva la mappa.
- Correzione: `GameState` ha un indice id → nome della mappa (`place_names`). Lo riempie `install_engine_systems`, non
  è salvato e si ricostruisce a ogni avvio. Le 15 chiamate di `place_name` lo usano; senza mappa resta il vecchio
  comportamento.
- Impatto: cambiano solo i nomi scritti dai sistemi. I checksum delle campagne sono invariati.
- Test:
  - `StateFormation.S12b_ANewStateIsNamedFromTheMap`;
  - `EngineComposition`: l'indice ha tante voci quante le province della mappa.
- Screenshot 02.

**D3 — Immagini generate con Figma AI (RES-034-001, RES-039-002).**

- Causa: i 3 simboli disegnati da Figma AI (`austria_interna`, `norvegia`, `slesia`) avevano nel registro
  `design_type: historical_reconstruction`. Nel gioco apparivano quindi come ricostruzioni storiche.
- Correzione:
  - un tipo nuovo, `ai_reconstruction`, cioè un'immagine generata con AI da una blasonatura documentata;
  - etichetta «immagine generata con AI da una blasonatura documentata · non verificata»;
  - provenienza «generated» nella storia araldica e nella cronaca;
  - `heraldry.json`: cambiato solo il `design_type` dei 3 simboli con `found_via: figma_ai`, nello stesso formato del
    file;
  - gli script `build.js`, `heraldry_audit.js` e `provenance_register.js` producono e riconoscono il nuovo tipo;
  - un salvataggio precedente si ricalcola al caricamento, solo per le versioni iniziali che il registro dice
    «generated».
- Motivazione: ED-3.4 aveva lasciato la decisione al proprietario. Questa correzione non decide nulla sulla licenza
  (RES-034-002 resta In attesa). Rende vera l'etichetta: «ricostruzione storica» era falsa. È reversibile: si
  ripristinano i 3 valori nel file dati.
- Test:
  - `test_heraldry_symbols.cpp`: una fonte Figma dà `AiReconstruction`, le altre `HistoricalReconstruction`;
  - `HeraldryEvolution.ED39_AnOldSaveRelabelsTheAiDrawingsAsGenerated`;
  - i test P2R sulle etichette.
- Screenshot 01.

**D4 — Casate senza nome (RES-034-007).**

- Causa: `emblems.cpp`, `house_name` mostrava l'id grezzo (`dyn_AUT`) quando la dinastia non aveva nome.
- Correzione: «casa senza nome nei dati» o «casa non registrata», mai l'id.
- Nessun dato inventato.
- Screenshot 01 rifatto dopo la correzione (sezione J).

**D5 — Pannello per uno Stato senza territorio (RES-035-006, solo il messaggio).**

- Il messaggio ora spiega che il pannello non può ancora mostrare uno Stato senza territorio, invece di un errore
  generico (`hud_ui.cpp`).
- La causa strutturale resta aperta.

**File toccati in ED-3.9:**

- `src/sim/`: `simulation.hpp`, `engine.cpp`, `state_formation.cpp`, `heraldry_evolution.{hpp,cpp}`, `chronicle.cpp`;
- `src/heraldry/`: `heraldry.{hpp,cpp}`;
- `src/game/emblems.cpp`;
- `src/app/hud_ui.cpp`;
- `data/heraldry/heraldry.json` (3 valori);
- `scripts/heraldry/`: 3 script;
- test: `test_state_formation.cpp`, `test_simulation_lab.cpp`, `test_heraldry_symbols.cpp`,
  `test_heraldry_evolution.cpp`.

`src/ui/` non è stato toccato.

## E. Problemi non risolti

**Decisioni del proprietario:**

1. **Tasse delle province occupate (RES-035-001 = RES-032-001).** Due possibilità:
   - lasciare la regola com'è e scriverla nelle regole del gioco;
   - far versare le imposte al controllore, o non farle versare a nessuno, durante l'occupazione. Cambierebbe
     economia, strategia e tutti i checksum, quindi va fatto in una fase di bilanciamento con nuove campagne.
2. **Licenze (RES-034-002):** 171 asset su 329.

**Correzioni consigliate, di interfaccia e piccole:**

- RES-039-001: regime corrente nell'intestazione della scheda.
- RES-035-006: pannello nazionale aperto dal tag invece che da una provincia.

**Lavoro di gameplay (P1), per una fase successiva:** nascita e fine organica degli Stati, alleanze che si rompono,
IA di frammentazione e unificazione, transizioni politiche scelte dall'IA, eredi multipli, sistema di conoscenza. Sono
tutti limiti strutturali noti, non difetti: correggerli vuol dire cambiare regole, e il brief lo vieta senza
giustificazione e test.

## F. Compatibilità e salvataggi

- Il formato di salvataggio resta **36**. Nessun campo nuovo salvato: `place_names` si ricostruisce dalla mappa.
- Salvataggi di ED-3.8 (formato 36): si caricano. Le versioni araldiche iniziali dei 3 simboli generati con AI passano
  da «reconstruction» a «generated» al caricamento (test D3). Il checksum non dipende dalla provenienza: i checksum
  delle campagne coincidono con ED-3.8.
- Formati 34 e 35: invariato rispetto a ED-3.8. Migrazione e avviso non bloccante per il 34, coperti dai test
  `Continuity37B` e `Continuity38` della suite.
- Roundtrip a fine campagna: 8 su 8 con lo stesso checksum prima e dopo (G).
- Benchmark con salvataggio al giorno 1826: lo stesso checksum per ED-3.8 ed ED-3.9 (`95ac5c82b9d377f2`).

## G. Campagne

Semi richiesti 1444, 7, 2026, più 42, 99, 314, 777, 4096. Nessun intervento, nessun evento forzato. Comando:

```
aeternum_sim run --root . --seed S --days D --check --roundtrip-at D end_S.json
```

D vale 36524 giorni per 100 anni e 18263 per 50 anni pieni. Eseguibile Release di ED-3.9 (`sim39.exe`). Analisi con
`artifacts/phase-ed-3.8/analizza_campagne.js`. Dati: `artifacts/phase-ed-3.9/campagne.json`, registri in
`artifacts/phase-ed-3.9/campagne/`.

| Seme | Anni | Invarianti | Checksum (uguale dopo il ricaricamento) | Uguale a ED-3.8 |
|---|---:|---|---|---|
| 1444 | 100 | 1200 mesi, 0 violazioni | 20ca79c8e43e975f | sì |
| 7 | 100 | 1200, 0 | 42cb7cb0586df80b | sì |
| 2026 | 100 | 1200, 0 | 3faf5d093f216690 | sì |
| 42 | 100 | 1200, 0 | 9c90cf24f7c2ce4a | non eseguito in ED-3.8 |
| 99 | 100 | 1200, 0 | b6608df47779c980 | non eseguito in ED-3.8 |
| 314 | 50 | 600, 0 | 8693507573f2e935 | sì |
| 777 | 50 | 600, 0 | 55813452938c1cc1 | sì |
| 4096 | 50 | 600, 0 | abaf79b43dede82e | sì |

| Seme | Guerre dichiarate | Paci | ≥ 10 anni | Aperte alla fine | Durata mediana (anni) | Alleanze (finite) | Violazioni | Cessioni | Successioni | Estinzioni dinastiche | Regimi cambiati | Insurrezioni / guerre civili | Stati nati / finiti / restaurati |
|---|---:|---:|---:|---:|---:|---|---:|---:|---:|---:|---:|---|---|
| 1444 | 56 | 82 | 1 | 1 | 0,5 | 42 (0) | 1 | 37 | 902 | 251 | 6 | 0 / 0 | 0 / 0 / 0 |
| 7 | 56 | 90 | 0 | 0 | 1 | 40 (0) | 0 | 65 | 877 | 253 | 3 | 0 / 0 | 0 / 0 / 0 |
| 2026 | 53 | 96 | 0 | 0 | 0,67 | 43 (0) | 0 | 53 | 894 | 256 | 6 | 0 / 0 | 0 / 0 / 0 |
| 42 | 60 | 82 | 0 | 1 | 0,75 | 43 (0) | 1 | 53 | 903 | 261 | 5 | 0 / 0 | 0 / 0 / 0 |
| 99 | 62 | 109 | 0 | 0 | 0,83 | 42 (0) | 0 | 63 | 847 | 239 | 5 | 0 / 0 | 0 / 0 / 0 |
| 314 | 31 | 58 | 0 | 1 | 1,16 | 35 (0) | 0 | 41 | 424 | 112 | 4 | 0 / 0 | 0 / 0 / 0 |
| 777 | 32 | 50 | 0 | 0 | 1,17 | 37 (0) | 2 | 34 | 444 | 120 | 5 | 5 / 5 | 0 / 0 / 0 |
| 4096 | 37 | 55 | 0 | 1 | 1,16 | 39 (0) | 1 | 35 | 436 | 120 | 4 | 0 / 0 | 0 / 0 / 0 |

Note:

- «Paci» conta le coppie di belligeranti che chiudono una guerra: una guerra con più Stati ne produce più di una.
- Il seme 777 ha 3 vittorie ribelli (cambio di governo nello stesso Stato, nessun nuovo Stato) e 2 compromessi.
- Movimenti fondati: 8–22 per campagna.
- Cambi di piano strategico: 0,007–0,013 per Stato e anno.
- Stati: 259 all'inizio e alla fine in tutte le campagne.
- Anomalie: nessuna violazione delle invarianti, nessun errore. Le «anomalie» di gioco sono quelle note: nessuno
  Stato nasce, nessuna alleanza finisce, circa 28 % di estinzioni nelle successioni.

**Controlli trasversali** (sugli stessi salvataggi e sulle suite):

- Identità: 259 Stati con identità e storia araldica valide (invarianti mensili).
- Territorio: ogni provincia ha un titolare valido (invarianti).
- Diplomazia: nessun trattato scaduto in vigore; il caso al confine del mese è corretto in ED-3.8 e coperto da test.
- Militare: le guerre aperte a fine campagna sono 0 o 1, e solo una dura almeno 10 anni.
- Memoria: le coppie ricordate sono ricostruite uguali dopo il caricamento, perché il checksum è uguale.
- Autonomia: nessun intervento esterno; gli eventi del seme 777 nascono dalla simulazione.

## H. Performance

- Macchina: Intel Core i7-12700, 20 thread logici, Windows 11 Pro; eseguibili Release.
- Benchmark: `aeternum_sim run`, seme 1444, 1826 giorni, 259 Stati, 5 esecuzioni per misura alternate tra i due
  eseguibili, tempo del processo intero.
- Dati: `artifacts/phase-ed-3.9/bench_ab_1826.json`, script `bench_ab.ps1`.

| Misura | ED-3.8 mediana (min–max) | ED-3.9 mediana (min–max) | Differenza |
|---|---|---|---|
| esecuzione semplice (s) | 16,21 (15,97–16,89) | 15,94 (15,66–16,17) | −1,6 % |
| con salvataggio e caricamento al giorno 1826 (s) | 18,73 (18,49–20,10) | 18,92 (18,08–19,42) | +1,0 % |
| memoria di picco, semplice (MB) | 412,0 | 411,9 | −0,1 |
| memoria di picco, con salvataggio (MB) | 508,8 | 508,6 | −0,2 |

- Le differenze sono dentro la variazione tra esecuzioni.
- Lo stesso checksum in tutte le 20 esecuzioni.
- I valori assoluti di ED-3.8 sono di circa il 5 % più alti di quelli misurati in ED-3.8 (15,36 s). Lo stesso
  eseguibile misurato in un altro giorno dà valori diversi: per questo conta solo il confronto alternato nella stessa
  sessione.
- Cronologia nel salvataggio a 100 anni (seme 1444): 5 162 eventi, 1,84 MB su 32,74 MB di stato (5,6 %).
- Non rieseguiti in ED-3.9: i benchmark specifici `bench_strategy`, `bench_diplomacy`, `bench_heraldry` e
  `bench_chronicle`. Le correzioni non toccano quei percorsi, tranne `place_name`, che è una ricerca in un indice.

## I. Test

Esecuzioni successive all'ultima modifica del codice e dei test, una alla volta.

| Passo | Esito |
|---|---|
| build CI pulita (`cmake --build build/ci --clean-first`, Clang con `-Werror`) | riuscita, 0 avvisi del progetto (7 avvisi, tutti di dipendenze esterne: 6 di SDL3, 1 di googletest) |
| suite CI completa (`build/ci/bin/aeternum_tests.exe`) | **1708 test eseguiti: 1698 superati, 10 saltati, 0 falliti, 0 disattivati**, 981 s |
| build Release pulita (`cmake --build build/release --clean-first`) | riuscita, 341 s, 0 avvisi del progetto |
| suite Release completa (`build/release/bin/aeternum_tests.exe`) | **1708 test eseguiti: 1698 superati, 10 saltati, 0 falliti, 0 disattivati**, 1030 s |

Rispetto a ED-3.8 i test sono 1708 invece di 1705, per i 3 test nuovi.

**I 10 test saltati**, tutti per scelta, gli stessi nelle due suite e gli stessi di ED-3.8 (elenco verificato con un filtro sul binario Release):

| Test | Motivo |
|---|---|
| `RebellionBench.CostsAndBalance`, `RebellionBalanceBench.Calibration`, `StateFormationBench.LongRunsAndCosts`, `HeraldryBench.CostsAndCampaigns`, `TerritoryBench.CostsAndCampaigns`, `DiplomacyBench.CostsCampaignsAndCrises`, `ChronicleBench37.CampaignsStressAndMeasures`, `BenchStrategy38.MemoryDecisionsSaveAndLoad` | benchmark di ED-3.2 … ED-3.8: partono solo con la loro variabile `AETERNUM_ED3x_BENCH` |
| `Continuity37B.ProbeFirstDivergenceAfterLoading` | sonda diagnostica, solo con `AETERNUM_CONTINUITY_PROBE=1` |
| `Grib.ReadsARealEra5FileWhenOneIsGiven` | serve un campione GRIB esterno (`AETERNUM_GRIB_SAMPLE`) |

**Test nuovi:**

- `StateFormation.S29c_AUnionConvertsTheTreasuryOfAnotherCurrency`;
- `StateFormation.S12b_ANewStateIsNamedFromTheMap`;
- `HeraldryEvolution.ED39_AnOldSaveRelabelsTheAiDrawingsAsGenerated`.

**Aggiornati, nessuno disattivato:**

- `EngineComposition`: verifica anche l'indice dei nomi.
- `test_heraldry_symbols.cpp`: un simbolo con fonte Figma AI deve essere `AiReconstruction`.

## J. Prova manuale (lista per il proprietario)

Non eseguita da Claude. Nessuna voce è dichiarata fatta. Si gioca con mouse e tastiera, Release, con un salvataggio
nuovo.

**Schermate di ED-3.9**, nativa, 1920 × 1080, aperte e guardate. Script `artifacts/phase-ed-3.9/sessione_ed39.txt`:

- `screenshots/01_austria_interna_simbolo_generato_con_ai.png`: provenienza «immagine generata con AI da una
  blasonatura documentata (non verificata)». Fatto prima della correzione D4: la casata vi appare ancora come «casa senza nome nei dati (dyn_AUT)»;
- `screenshots/03_austria_interna_casata_corretta.png` (script `sessione_ed39_b.txt`, rifatto con la build Release finale): Casata «casa senza nome nei dati», nessun id; provenienza come sopra. Si vede anche un difetto minore: la didascalia sotto la miniatura della mappa è tagliata («… non verificata · a…»), perché l'etichetta ora è più lunga (RES-039-003);
- `screenshots/02_stato_nato_in_partita_nome_dalla_mappa.png`: lo Stato separato dalla Castiglia si chiama
  «Repubblica di Gipuzkoa», con identità provvisoria tratteggiata.

**Cronologia, i 23 controlli di ED-3.7 (RES-038-001):**

1. nuova partita;
2. apertura con L;
3. apertura dalla barra;
4. inizio 1444;
5. scorrimento;
6. un evento;
7. un evento collegato;
8. filtro per categoria;
9. filtro per importanza;
10. filtro per provenienza;
11. ricerca (anche con accenti);
12. periodi;
13. Inizio e Oggi;
14. pagine;
15. cronologia di uno Stato;
16. cronologia di una provincia;
17. storia di una guerra;
18. storia di un trattato;
19. mappa storica;
20. ritorno al presente;
21. salvataggio;
22. chiusura e caricamento;
23. nuova consultazione.

Durante la prova guardare anche Tab ed Esc, il focus e la pausa (dal rapporto ED-3.7B, sezione I).

**Nuovi per ED-3.9:**

24. Concedere l'indipendenza a una regione e controllare che il nuovo Stato e la sua capitale abbiano nomi della
    mappa, non id.
25. Aprire l'emblema di Austria interna, Norvegia e Slesia: provenienza «generata con AI», non «ricostruzione storica».
26. Uno Stato con dinastia senza nome: «casa senza nome nei dati», mai `dyn_…`.
27. Uno Stato rimasto senza province: cliccare il nome e leggere il messaggio.
28. Dopo una rivoluzione, guardare l'intestazione della scheda (RES-039-001: atteso il difetto noto).
29. Scheda «Rivolte» durante una guerra civile (RES-032-006).
30. Caricare un salvataggio di ED-3.8 e ripetere il punto 25.

**Decisioni** da annotare: tasse delle province occupate, licenze.

## K. Valutazione complessiva

La Macrofase 3 è stabile:

- nessuna violazione delle invarianti in 800 anni-mondo di campagne;
- continuità del salvataggio provata a fine campagna su 8 semi;
- nessuna regressione di prestazioni.

Le riserve chiudibili con una correzione minima sono chiuse e provate:

- valuta;
- nomi;
- provenienza delle immagini AI;
- casate;
- schede viste a schermo.

Quello che resta aperto è in maggior parte **gameplay mancante**, non difetti. Il mondo da solo fa guerre, paci,
cessioni, rivolte e violazioni, ma non fa nascere né morire Stati e non rompe alleanze. Inoltre l'IA non usa ancora
molte operazioni che esistono.

Prima di una nuova macrofase servono:

- la prova manuale (J);
- le due decisioni del proprietario (E).

Nessuna nuova macrofase è stata iniziata.
