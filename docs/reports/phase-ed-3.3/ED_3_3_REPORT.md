# ED-3.3 — Nascita e dissoluzione delle nazioni

Macrofase «Evoluzione dinamica del mondo e degli Stati». Fase precedente: ED-3.2 («Ribellioni, rivolte e guerre civili»,
proposta come completata con riserve, [ED_3_2_REPORT.md](../phase-ed-3.2/ED_3_2_REPORT.md)).

Esito proposto: **completata con riserve** (sezione 22). In attesa della revisione del proprietario. ED-3.4 non è iniziata.

## 1. Audit iniziale

Verificato nel codice prima di scrivere il sistema.

| Ambito | Prima di ED-3.3 | Intervento |
|---|---|---|
| Registro degli Stati | `world::Campaign::nations` (300 voci del 1444) dentro `GameState`; nessun registro parallelo. Nessuno Stato poteva nascere: il salvataggio ricostruiva le nazioni dallo scenario. | Resta l'unico registro. Uno Stato nato in partita vi viene aggiunto con tag `N###`; il salvataggio (formato 30) lo scrive per intero e lo ricrea. |
| Identificativi | Tag dello scenario (3 lettere). Nessun contatore. | `GameState::next_state_number`, salvato, mai riutilizzato; `new_state_tag` salta anche un tag eventualmente già presente. |
| Fine di uno Stato | Uno Stato senza province restava nel registro come «senza territorio» (`existence()` della 3.1); la diplomazia lo escludeva già (`alive()` = ha province). Nessuna dissoluzione. | `StateIdentity::dissolved` (giorno), esilio distinto dall'assenza di territorio, dissoluzione transazionale. |
| Trasferimento di province | Solo i trattati di pace (`war_peace.cpp transfer_province`) e l'unione delle corone (`succession.cpp incorporate`) cambiavano proprietario; nessuna delle due scriveva il cambio di proprietario nella storia della provincia. | Una sola funzione (`move_province`) per ED-3.3; le due esistenti ora registrano il proprietario (`province_history`, kind `owner`). |
| Esiti delle rivolte | ED-3.2: un movimento indipendentista vittorioso otteneva solo un'autonomia (candidato per ED-3.3). | Con le regole degli Stati la vittoria fonda lo Stato; senza requisiti resta l'autonomia di ED-3.2. Una regione autonoma può dichiararsi indipendente. |
| Riconoscimento | Inesistente: ogni Stato era riconosciuto da tutti. | Liste `recognized_by` / `refused_by` sugli Stati nati in partita; gli Stati dello scenario restano riconosciuti da tutti. |
| Identità (3.1) | `StateIdentity`: nomi, titolo, governo, regime, ideologia, simbolo, storia dei nomi. | Estesa con origine, continuità, predecessori/successori, tipo di nome e di emblema, colori, esilio, dissoluzione, riconoscimento. |

## 2. Architettura precedente

- Mese: economia → politica → statehood (3.1) → ribellione (ED-3.2) → diplomazia → IA.
- `world::Nation` (tag, nome, colore, capitale, tipo di entità) nel registro della campagna; `StateIdentity` nella 3.1.
- `existence(s, tag)`: `exists | without_territory | dissolved` (quest'ultimo mai raggiunto prima di ED-3.3).
- Invarianti (`sim/invariants.cpp`): province, eserciti, relazioni, registri di guerra, movimenti di ED-3.2.

## 3. Architettura introdotta

File nuovi:

- `data/rules/states.json` — tutte le soglie (fondazione, IA del predecessore, capitale, nomi generati, regimi,
  riconoscimento, dissoluzione, restaurazione, crollo, tavolozza). Sono convenzioni di gioco, non dati storici.
- `src/sim/state_formation.hpp/.cpp` — regole, fondazione, dissoluzione, frammentazione, unificazione,
  restaurazione, riconoscimento, capitali, mese, interrogazioni.
- `src/game/state_history_card.hpp/.cpp` — la scheda «Stato» del pannello nazionale.
- `tests/test_state_formation.cpp` — i 48 scenari del brief (31 test, alcuni coprono più numeri, più una regressione).
- `tests/bench_state_formation.cpp` — simulazioni lunghe e benchmark (solo con `AETERNUM_ED33_BENCH`).

File modificati in `src/sim/` (autorizzati dal brief solo per gli Stati dinamici; ciascuno motivato):

| File | Modifica | Motivo |
|---|---|---|
| `simulation.hpp` | `StateIdentity` +21 campi, `PoliticalEvent` +7, `GameState::next_state_number`, `is_dissolved()` | dati degli Stati dinamici, eventi di trasformazione |
| `simulation.cpp` | checksum: identità degli Stati dinamici, dissolti o senza territorio | determinismo dei nuovi dati; i salvataggi precedenti mantengono il loro checksum |
| `statehood.cpp/.hpp` | `existence()` restituisce anche `exile` | esilio distinto dalla dissoluzione |
| `rebellion.hpp/.cpp` | `RebellionContext::states`; la vittoria indipendentista chiama `found_from_movement` | integrazione ED-3.2 → ED-3.3 |
| `war_peace.cpp` | `transfer_province` registra il cambio di proprietario | storia delle province (test 14, restaurazioni) |
| `succession.cpp` | `incorporate` registra i proprietari e dissolve lo Stato assorbito (`absorb_state`) | un'unione delle corone non lascia uno Stato vuoto non dissolto |
| `diplomacy.cpp`, `policy.cpp` | riconoscimento richiesto per relazioni, alleanze, trattati commerciali | uno Stato non riconosciuto non stipula accordi |
| `politics.cpp`, `dynasty.cpp` | i cicli mensili/annuali saltano gli Stati dissolti | uno Stato dissolto non è attivo |
| `journal.cpp` | 10 tipi di voce nel giornale (mondo / proprio / avvisi) | notifiche |
| `engine.hpp/.cpp` | `EngineRules::states`, `install_states` dopo la ribellione, 32 sistemi canonici | composizione |
| `invariants.cpp` | blocco ED-3.3: tag duplicati; proprietario e controllore esistenti e non dissolti; nessuna guerra, alleanza, registro di guerra o esercito di uno Stato dissolto o inesistente; predecessori ↔ successori coerenti; Stati dinamici con data di fondazione, corte, istituzioni, capitale propria, storia del proprietario per ogni provincia; contatore dei tag oltre quelli usati | coerenza |
| `save.hpp/.cpp` | formato 30 | persistenza |

Altri: `src/CMakeLists.txt`, `tests/CMakeLists.txt`, `src/app/panel_ui.cpp`, `src/game/hud.cpp`, `tests/test_simulation_lab.cpp` (31 → 32 sistemi).

Il sistema mensile `"states"` gira dopo `"rebellion"` e prima di `"diplomacy"`. Non estrae numeri casuali: ogni decisione è
una regola sui valori della simulazione.

## 4. Sistema di fondazione

`found_state(s, contesto, richiesta)` è **una transazione**:

1. `plan_founding` controlla tutto senza toccare il mondo: Stato d'origine esistente e non dissolto; ogni provincia una
   sola volta e dello Stato d'origine; almeno `min_provinces` (2) province, salvo frammentazioni; mai tutto il territorio
   per una secessione; territorio contiguo (grafo terrestre); province contese valide e non anche assegnate; eserciti
   ceduti dello Stato d'origine; movimento esistente, dello Stato e non già fondatore; capitale dello Stato e in mano sua
   o del movimento; nome (dato, dello Stato restaurato, o generato e dichiarato tale).
2. Si copia `GameState`, si applica (`commit_founding`, 10 passi: registro, province, tesoro, corte, istituzioni e
   identità, eserciti, movimento, relazioni, capitali, cronologia), si verificano gli invarianti: se ne compare uno nuovo,
   o il commit fallisce, la copia torna intera. Il test 8 lo prova con `fail_after_commit_for_tests`.

Vie di fondazione realmente collegate al gioco:

| Origine | Come nasce | Collegata al mese |
|---|---|---|
| `civil_war` / `independence` | vittoria di un movimento indipendentista (ED-3.2 `end_conflict` → `found_from_movement`): organizzazione ≥ 300, il suo schieramento tiene ≥ metà delle province del movimento | sì (sistema `rebellion`) |
| `secession` | una regione autonoma (`autonomous_regions`: movimento indipendentista non in armi, province ancora autonome, qualunque sia stato poi l'esito del movimento) da ≥ 24 mesi, con malcontento medio ≥ 300, si dichiara indipendente; il predecessore (IA) accetta se debole (legittimità < 300, stabilità < -1, o già in guerra), altrimenti guerra d'indipendenza con milizia | sì (sistema `states`) |
| `secession` concessa | il giocatore concede l'indipendenza a una sua regione autonoma (scheda «Stato») | azione del giocatore |
| `fragmentation` (crollo) | Stato non del giocatore con ≥ 2 movimenti indipendentisti in armi e legittimità < 150: ogni movimento con territorio diventa successore | sì (sistema `states`) |
| `fragmentation` / `successor` | `fragment_state` (gruppi di province, con o senza Stato che continua) | API, nessuna decisione IA che la chiami |
| `unification` | `unify_states` (`merge` o `new`), richiede unione delle corone, vassallaggio o opinioni reciproche ≥ 100 | API; l'unione delle corone dinastica (già esistente) ora dissolve lo Stato assorbito |
| `restoration` | `restore_state`, o automatica se ≥ 60 % delle province di un nuovo Stato fu di uno Stato dissolto | automatica solo dentro una fondazione da movimento |

Nuovo Stato: corte con il capo del movimento come sovrano (rimosso da fazioni ed erede del vecchio Stato) o un consiglio;
istituzioni costruite da `build_polities` come per gli Stati dello scenario; regime `principality` con capo,
`provisional_government` senza; tesoro: quota del predecessore proporzionale allo sviluppo preso (trasferimento, mai denaro
nuovo); stessa valuta del predecessore.

## 5. Sistema di dissoluzione

- Uno Stato che perde l'ultima provincia **non** è dissolto: con un sovrano vivo è `exile`, senza è `without_territory`
  (evento registrato; giorno in `landless_since`; se riprende territorio torna `exists`).
- È dissolto dalle regole dopo 120 mesi senza territorio e senza guerre, o 24 mesi senza territorio e senza nessuno che
  lo guidi. **Mai lo Stato del giocatore.** Gli Stati dello scenario senza territorio nel 1444 non contano (`ever_held`).
- `dissolve_state` (transazione): pace bianca in ogni guerra, registri di guerra, offerte, relazioni, trattati, tregue,
  proposte, unioni delle corone, contese, riparazioni eliminati; eserciti e comandanti al successore che ne conserva la
  continuità oppure sciolti; tesoro al continuatore (nessuna conversione di valuta: scorciatoia dichiarata); rivendicazioni
  e movimenti chiusi; capitale vuota; identità e storia **restano** nell'archivio.

## 6. Stati successori

`fragment_state(tag, gruppi, continuing, causa)`: ogni gruppo diventa un nuovo Stato (`origin = fragmentation`,
`predecessors` = lo Stato diviso); con `continuing ≥ 0` il gruppo indicato resta allo Stato originale, che continua con il
suo tag; con `-1` lo Stato è dissolto e ha come successori tutti i nuovi. La continuità giuridica: `continuity` =
`new | continuing | restored | claimed`, `continuity_of` = lo Stato continuato; `dissolve_state` con `continuity_to`
la assegna a un successore (test 25).

## 7. Unificazioni

- `merge`: B confluisce in A, che resta con il suo tag; B dissolto con `absorbed_by = A`.
- `new`: nasce un nuovo Stato (origine `unification`, nome «Unione di …» generato) sul territorio di A, con la capitale di A,
  poi vi confluisce B; A e B dissolti, entrambi predecessori.
- Requisito: un legame (unione delle corone, vassallaggio, unione personale) o opinioni reciproche ≥ 100; mai in guerra
  tra loro; il giocatore non viene assorbito e non confluisce in un nuovo Stato.
- **Annessione ≠ unificazione**: un trattato che prende tutte le province registra `annexation` e lascia lo Stato in esilio
  o senza territorio, non dissolto e non unito (test 30).
- Federazioni: **non implementate** (§22).

## 8. Restaurazioni

Uno Stato dissolto è restaurato con un **nuovo** tag (mai il vecchio), il suo ultimo nome (con il tipo di nome
originale), il suo simbolo se ne aveva uno, `continuity = restored`, `continuity_of` = lo Stato restaurato, che resta
dissolto: la storia non viene riscritta (test 28). Requisito: ≥ 60 % delle province richieste furono sue
(`former_territory`, dalla storia delle province).

## 9. Gestione delle province

Ogni cambio di proprietario passa da `move_province`: registra `owner` (da, a) nella storia, azzera il controllore
(salvo un terzo Stato in guerra con il nuovo proprietario), chiude occupazione, cessione e `taken_from`. Le province
contese restano al vecchio proprietario con una rivendicazione del nuovo Stato (`ProvinceState::claims`, salvate dal
formato 30). Le capitali: il nuovo Stato sceglie per sviluppo, origine del movimento, controllo, ex capitale; il vecchio
sposta la capitale se l'ha persa (evento `capital_moved`); ogni mese uno Stato con una capitale non sua la sposta.

## 10. Gestione degli eserciti

- Eserciti del movimento (`~R<id>`) → nuovo Stato, ordini azzerati, comandanti con loro; battaglie tra le parti chiuse.
- Eserciti del vecchio Stato ceduti dall'accordo → nuovo Stato; gli altri restano al vecchio Stato e, se si trovano nel
  nuovo territorio e non c'è guerra, ricevono l'ordine di rientro.
- Reclutamenti del vecchio Stato in province perse annullati.
- Regione che si dichiara indipendente senza eserciti ribelli: milizia di fanteria (1 per provincia, max 6).
- Dissoluzione: eserciti al continuatore o sciolti. L'invariante «nessun esercito di uno Stato dissolto o inesistente» è
  controllato (test 18).

## 11. Diplomazia

- Riconoscimento: nessuno all'inizio, salvo il predecessore se ha accettato. Ogni mese giudicano solo gli Stati in
  contatto (predecessore, suoi alleati, confinanti): il predecessore riconosce solo in pace con tregua; i suoi alleati
  non riconoscono finché lui non lo fa; gli altri dopo 6 mesi se l'opinione ≥ -20, altrimenti rifiutano e riconsiderano
  ogni 12 mesi. Il giocatore decide dalla scheda. Uno Stato non riconosciuto esiste comunque.
- Senza riconoscimento reciproco: nessuna alleanza, patto, matrimonio, trattato commerciale (`basic_pair`,
  `can_propose_alliance`, `can_propose_trade_treaty`).
- Guerra d'indipendenza: relazione di guerra + registro (`goal = independence`).
- Nessun riferimento a Stati dissolti in guerre, relazioni, trattati (invariante + test 37).

## 12. IA

Non c'è un'IA nuova: i nuovi Stati entrano nei cicli esistenti perché hanno province (`ai_economy`, `ai_military`,
`ai_diplomacy`, politica, dinastie). Il test 38–39 fa girare l'intero motore un anno con due successori: entrambi tengono
conti propri, ricevono voci di registro proprie, hanno corte e istituzioni distinte. L'IA del predecessore decide se
accettare una dichiarazione d'indipendenza (`predecessor_ai`). **Parziale**: nessuna IA *decide* di frammentare,
unificare o restaurare (vedi §22).

## 13. Identità nazionale

Costruita sulla 3.1 (`build_identities`), poi completata: nome ufficiale e breve, titolo, regime, origine (con nota),
movimento e guerra civile d'origine, predecessori/successori, continuità. Il tipo di nome è dichiarato: `historical`
(dati dello scenario), `reconstruction`, `generated` (fatto dal gioco, «Repubblica di …», «Governo provvisorio di …»,
«Principato di …», «Unione di …»; mai presentato come storico). Emblema: `provisional` («identità provvisoria AETERNUM»,
nessun simbolo storico inventato), `restored` per una restaurazione. Colori: il più distante da quelli dei vicini nella
tavolozza delle regole. Gli emblemi originali dei nuovi Stati sono materia di ED-3.4.

## 14. Interfaccia

- Mappa: i colori politici leggono il registro, quindi un nuovo Stato appare con i suoi confini al cambio (test 40); il
  pannello si aggiorna (`apply_mode`) dopo un'azione `stf:`.
- Selezione: un clic su una provincia del nuovo Stato lo seleziona (test 41); uno Stato dissolto non ha province e non è
  selezionabile come attivo.
- Scheda «Stato» (dopo «Rivolte»): esistenza e continuità, riconoscimento (azioni del giocatore `stf:recognize|refuse`),
  regioni autonome del giocatore (`stf:grant`), cronologia delle trasformazioni, archivio degli Stati dissolti (test 42).
- Giornale: fondazioni, restaurazioni, dissoluzioni, unificazioni, esili, annessioni come notizie del mondo; secessioni,
  capitale spostata, riconoscimenti per il giocatore (test 43).
- Corretto in questa fase: i titoli delle schede della barra (calcolati senza costruire la parte Politica) non elencavano
  «Rivolte» di ED-3.2; ora elencano «Rivolte» e «Stato» con le stesse condizioni dei costruttori.

Verifica nel gioco vero (`aeternum.exe` con script, finestra nascosta, cartella di salvataggi temporanea): `card inventory VEN` elenca 13 schede, «Stato» dopo «Rivolte», 2 sezioni e 6 righe per uno Stato dello scenario. **Non verificato**: `card check` (il clic scriptato sull'identità in barra non apre il pannello in modalità screenshot), nessuna immagine della scheda di uno Stato nato in partita, nessuna partita giocata a mano.

## 15. Persistenza

Formato 30: nazioni dinamiche salvate per intero (`"dynamic": true`) e ricreate al caricamento; blocco identità `"ed33"`;
campi nuovi degli eventi; `next_state_number`; rivendicazioni delle province. Il test 44–46 salva una partita del motore
completo con uno Stato in guerra d'indipendenza, uno dissolto e un riconoscimento, la ricarica, confronta identità,
relazioni, registri e checksum, poi fa avanzare entrambe 120 giorni: stesso checksum.

## 16. Compatibilità dei salvataggi

Migrazione 29 → 30 senza modifiche (nessuno Stato dinamico, nessuna rivendicazione): un salvataggio del formato 29 si
carica con lo stesso checksum (test 44b). Il checksum include le identità solo per Stati dinamici, dissolti o senza
territorio, quindi i salvataggi precedenti mantengono il loro valore. I salvataggi dell'utente non sono stati toccati.

## 17. Test CI e Release

`tests/test_state_formation.cpp`: 31 test sui 48 scenari del brief, sul mondo del 1444 con le regole vere e il grafo
terrestre vero. Corrispondenza:

| Scenari | Test |
|---|---|
| 1, 16 | `S01_S16_AVictoriousMovementFoundsAStateWithItsArmies` |
| 2 | `S02_NoStateWithoutTheRequirements` |
| 3 | `S03_AnIndependentistCivilWarEndsWithANewState` (attraverso il sistema di ribellione) |
| 4 | `S04_ARevolutionChangesTheGovernmentNotTheMap` |
| 5 | `S05_AnAutonomousRegionIsNotAState`, `S05b_AnAutonomyOutlivesItsMovement` |
| 6, 7 | `S06_S07_PermanentUniqueIds` |
| 8 | `S08_AFailedFoundingLeavesTheWorldUntouched` (rifiuto e rollback dopo il commit: stesso checksum) |
| 9, 10, 11, 14 | `S09_S10_S11_S14_ProvincesPassWithTheirHistory` |
| 12, 13 | `S12_S13_CapitalsOfBothStates` |
| 15 | `S15_ContestedProvincesStayWithAClaim` |
| 17, 18, 19, 20 | `S17_S18_S19_S20_ArmiesAfterASecession` |
| 21, 22, 23 | `S21_S22_S23_ExileThenDissolution`, `S23b_ALandlessCouncilEndsSooner` |
| 24, 25, 26 | `S24_S25_S26_FragmentationAndContinuity` |
| 27 | `S27_ADissolvedStateIsNotActive` |
| 28 | `S28_RestorationTakesANewId` |
| 29, 31, 32, 33 | `S29_S31_S32_S33_TwoStatesUnify`, `S29b_AStateJoinsAnother` |
| 30 | `S30_AnnexationIsNotUnification` |
| 34, 35, 36, 37 | `S34_S35_S36_S37_RecognitionAndWars`, `S36b_ThePredecessorRecognisesAfterPeace` |
| 38, 39 | `S38_S39_TheAiGovernsNewStates` (motore completo, un anno) |
| 40, 41, 42 | `S40_S41_S42_MapSelectionArchive` |
| 43 | `S43_Notifications` |
| 44, 45, 46 | `S44_S45_S46_DynamicStatesSurviveASave`, `S44b_AFormat29SaveLoads` |
| 47 | `S47_TheChronologyKeepsTheWholePath` |
| 48 | `S48_InvariantsAfterAComplexSequence` |
| regressione | `AnOrdinaryYearIsTheSameWithTheSystem` (un anno del motore con e senza «states»: stesso checksum) |

Stati dinamici creati nei test: **46** fondazioni riuscite nei 31 test, contate con una stampa temporanea nel commit di
fondazione (poi rimossa): 1–6 per test, la fondazione annullata del test 8 esclusa. Più quelli delle simulazioni lunghe:
8 nella sequenza forzata, 60 nel banco «molti Stati», 0 nelle tre campagne ordinarie (§18).

Aggiornato: `test_simulation_lab.cpp` (31 → 32 sistemi canonici).

Esecuzioni complete, una dopo l'altra (mai in parallelo), sul codice finale:

| Build | Test | Superati | Saltati | Falliti |
|---|---|---|---|---|
| CI (`build/ci`) | 1 583 | 1 580 | 3 | 0 |
| Release (`build/release`) | 1 583 | 1 580 | 3 | 0 |

Saltati: i due banchi (ED-3.2, ED-3.3), che girano solo con la loro variabile d'ambiente, e la lettura di un file ERA5
reale non presente. Prima di ED-3.3: 1 551 test.

Difetti trovati dai test e corretti in questa fase:

1. **Giorni seriali negativi.** I giorni del 1444 sono negativi: `can_declare_independence` partiva da 0 come «ultimo
   giorno di autonomia», così ogni autonomia sembrava sempre «troppo recente» e nessuna regione poteva mai dichiararsi
   indipendente. Corretto (`numeric_limits<int>::min()`); lo prova S05.
2. **Capitale di uno Stato del 1444 spostata.** La regola mensile spostava la capitale di BAH (Bidar, `ind_karnataka`,
   che nei dati del 1444 appartiene a VIJ): un cambiamento del comportamento dello scenario. Ora si sposta solo la
   capitale di uno Stato nato in partita o una capitale **persa in partita** (registrata nella storia della provincia).
   Prova: un anno del motore con e senza il sistema dà lo stesso checksum.
3. **Regioni autonome invisibili.** L'IA del governo di ED-3.2 negozia un compromesso (autonomia) prima della vittoria
   dei ribelli; il movimento poi si scioglie e il suo esito non contiene più «autonomia», quindi la lista dei candidati di
   ED-3.2 lo perdeva e la via della dichiarazione non si apriva mai. ED-3.3 ha ora il suo predicato (`autonomous_regions`,
   sulle province ancora autonome). Lo prova S05b.
4. Titoli della barra della parte Politica senza «Rivolte» (difetto di ED-3.2) e ora anche senza «Stato»: corretto (§14).

## 18. Simulazioni di lungo periodo

Banco `tests/bench_state_formation.cpp`, build Release, risultati in [bench_ed33.json](bench_ed33.json). Nessun numero
qui è stimato salvo dove detto.

**Campagne ordinarie** (motore completo, nessun intervento, 20 anni, tre semi):

| Seme | ms/anno | Stati nati | Stati dissolti | Movimenti indipendentisti | Regioni autonome a fine corsa | Invarianti violati |
|---|---|---|---|---|---|---|
| 1444 | 3 813 | **0** | 0 | 3 | 0 | 0 |
| 1515 | 4 058 | **0** | 0 | 3 | 0 | 0 |
| 2024 | 4 097 | **0** | 0 | 2 | 0 | 0 |

In 60 anni di gioco simulato **nessuno Stato nasce da solo**. Il sistema funziona quando le condizioni ci sono (sotto),
ma la dinamica di ED-3.2 le produce di rado: pochi movimenti indipendentisti (2–3 in 20 anni), l'IA del governo
negozia prima della sconfitta, il malcontento delle regioni autonome si spegne. Non ho ritarato ED-3.2 (fuori dal
mandato di questa fase): è la riserva principale (§22).

**Movimento indipendentista in guerra civile, attraverso il motore**, osservato mese per mese fino a 10 anni:

| Variante | Esito |
|---|---|
| Lo Stato (CAS) conserva i suoi eserciti | dopo 120 mesi la guerra civile è ancora aperta: nessuna vittoria né sconfitta |
| Lo Stato senza eserciti | al 3° mese l'IA del governo negozia un compromesso (autonomia); il movimento si scioglie al 16° mese. Nessuno Stato. |

La via «vittoria dei ribelli → nuovo Stato» è quindi provata dai test (S01, S03, S47), non da una partita lasciata
correre: le regole di vittoria di ED-3.2 (capitale, metà dello Stato, o forze doppie per 3 mesi) sono quasi
irraggiungibili per una regione di uno Stato grande.

**Sequenza forzata** (secessione di 6 province → frammentazione in 3 → unificazione in un nuovo Stato → secessione con
guerra d'indipendenza → secessione, annessione, dissoluzione → restaurazione), poi 10 anni di motore: 8 Stati dinamici
(N001–N008), 4 dissolti, 4 esistenti dopo 10 anni (compreso quello della guerra d'indipendenza); 18 riconoscimenti;
0 invarianti violati a ogni passo e alla fine. 10 anni: 31,9 s (3,2 s/anno, come senza).

**Molti Stati dinamici**: 60 secessioni di due province da tutti gli Stati IA con almeno 8 province; 5 anni dopo, 60
esistono ancora, 149 riconoscimenti, 0 invarianti violati.

## 19. Benchmark

Build Release, stessa macchina. Il primo motore cronometrato in un processo è più veloce di circa il 40 % (già osservato
in ED-3.2): si confrontano i secondi giri.

| Misura | Valore |
|---|---|
| Un anno del motore, senza «states» / con (2° giro) | 3 314 ms / 3 258 ms — differenza nel rumore; checksum identico |
| Un anno con 60 Stati dinamici in più (5 anni) | 3 094 – 3 618 ms |
| `found_state` (media / massimo su 60) | 40,3 ms / 62,7 ms |
| Secessione, frammentazione in 3, unificazione «new», restaurazione | 47 / 91 / 121 / 36 ms |
| `dissolve_state` | 45 ms (35 ms nella sequenza) |
| Mese del sistema «states» con 60 Stati dinamici | 1,04 ms |
| Colori della mappa politica (`political_colors`, 360 Stati) | 2,05 ms |

Il costo di una fondazione è quasi tutto la transazione: una copia completa di `GameState` e due controlli completi
degli invarianti. È accettabile per eventi rari (qualche decina di millisecondi una volta); non lo sarebbe per decine di
trasformazioni nello stesso mese. IA: nessun costo separabile misurato; il costo dell'IA è dentro l'anno del motore, che
con 60 Stati in più non cresce in modo misurabile.

## 20. Memoria

Due grandezze distinte:

- **Stimata** (contenitori dei dati di ED-3.3: nazioni e identità degli Stati dinamici, campi ED-3.3 di ogni identità,
  eventi di trasformazione): 19,8 KB in una campagna ordinaria (i campi vuoti di 300 identità), 72 KB nella sequenza
  (8 Stati), 314 KB con 60 Stati dinamici.
- **Reale del processo** (Windows, memoria privata): 288–289 MB a fine campagna ordinaria; nel banco dei 60 Stati da
  282,1 MB prima delle secessioni a 314,2 MB dopo 5 anni (+32 MB). La differenza comprende tutto ciò che altri sistemi
  tengono per 60 Stati in più (economia, mercati, politica, corte, IA) e l'allocatore: non è attribuibile solo a ED-3.3,
  che ne stima 0,3 MB. Picco del processo di test 411,8 MB (raggiunto prima, durante il caricamento).

## 21. Problemi aperti

- **Nessuno Stato nasce da solo in 20 anni** (tre semi). Dipende dal bilanciamento di ED-3.2 (frequenza dei movimenti
  indipendentisti, compromessi dell'IA, regole di vittoria, decadimento del malcontento).
- Una guerra civile indipendentista contro uno Stato armato resta aperta oltre 10 anni (ED-3.2: nessuna uscita dallo
  stallo per una regione).
- Nessuna IA decide di frammentare, unificare (fuori dall'unione delle corone dinastica già esistente) o restaurare:
  queste operazioni esistono, sono provate, ma solo il gioco a regole (crollo, dichiarazione, vittoria) e le API le
  chiamano.
- Il giocatore non può dichiarare guerra d'indipendenza né chiedere un'unificazione dalla scheda: può solo concedere
  l'indipendenza e riconoscere/ritirare il riconoscimento.
- Tesoro e valuta: nessuna conversione quando passano denaro tra Stati di valute diverse (scorciatoia dichiarata nel
  codice); i nuovi Stati usano la valuta del predecessore.
- Le fondazioni costano 35–120 ms ciascuna (copia transazionale del mondo).
- Federazioni: non implementate.
- Scheda «Stato» non vista a schermo per uno Stato nato in partita; `card check` non eseguito.
- Emblemi: solo «identità provvisoria» (nessun emblema originale generato) — previsto per ED-3.4.

## 22. Riserve

Contro i criteri di accettazione del brief:

| Criterio | Stato |
|---|---|
| Gli Stati possono nascere realmente | **Sì, con riserva**: tutte le vie funzionano e sono collegate al mese, ma in 60 anni di campagne ordinarie nessuna si è attivata |
| ID permanenti | sì |
| Identità e governo validi | sì |
| Province trasferite correttamente | sì |
| Capitali coerenti | sì |
| Eserciti gestiti | sì |
| Dissoluzione | sì |
| Successori rappresentabili | sì |
| Unificazioni | sì (merge e new); **federazioni no** |
| Restaurazioni | sì |
| Diplomazia riconosce le entità dinamiche | sì |
| L'IA governa le nuove nazioni | sì per economia, esercito, diplomazia, politica; **parziale**: nessuna IA di frammentazione/unificazione/restaurazione |
| Mappa aggiornata | sì (test sui colori, selezione) |
| Cronologia | sì |
| Salvataggi | sì (formato 30, migrazione 29 → 30) |
| Determinismo | sì (ricaricamento + 120 giorni; anno con/senza il sistema) |
| Invarianti | sì (0 violazioni in test e simulazioni) |
| Prestazioni misurate | sì |

Esito proposto: **completata con riserve**. La riserva sostanziale è che, con il bilanciamento attuale di ED-3.2, il
mondo non genera Stati da solo; le altre sono parti dichiarate parziali (federazioni, IA delle trasformazioni volontarie,
azioni del giocatore limitate, emblemi provvisori).

## 23. Preparazione per ED-3.4

- Ogni Stato nato in partita ha `emblem_kind = provisional`, `colors` (secondo colore della tavolozza) e una nota che
  rimanda a ED-3.4: il punto dove generare un emblema originale AETERNUM, mai presentato come storico.
- `name_kind` distingue già nomi storici, ricostruzioni e nomi generati: la base per nomi più ricchi.
- `origin`, `origin_movement`, `predecessors`, `continuity` danno all'araldica e ai nomi ciò che serve per derivare
  un'identità da quella del predecessore o del movimento.
- Da decidere con il proprietario prima di ED-3.4: se ritoccare il bilanciamento di ED-3.2 (frequenza e vittorie dei
  movimenti indipendentisti) perché gli Stati nascano anche senza intervento.

