# ED-3.5 — Evoluzione territoriale e geopolitica: rapporto

Data: 4 dicembre 2026. Brief: «AETERNUM — ED-3.5 — Evoluzione territoriale e geopolitica».
Audit preliminare: [ED_3_5_TERRITORIAL_AUDIT.md](ED_3_5_TERRITORIAL_AUDIT.md) (problemi P1–P8).
Esito proposto: **completata con riserve**, in attesa di revisione. ED-3.6 non è iniziata.

## 1. Principio

`world::ProvinceState::owner`, `controller` e `claims` restano l'**unica verità** su chi possiede, chi tiene e chi
rivendica una provincia. ED-3.5 non introduce un secondo registro dei proprietari. Aggiunge:

- un unico passaggio di sovranità atomico;
- una cronologia per evento;
- un registro delle rivendicazioni con provenienza;
- lo stato territoriale, la continuità, le exclavi e le enclavi, sempre **derivati** e mai salvati;
- le invarianti che legano i registri alle province.

Proprietà e controllo restano separati:

- un'**occupazione** cambia solo `controller`;
- il **proprietario** cambia solo con un'operazione legittima, sempre attraverso `transfer_provinces`:
  - un trattato;
  - una fondazione o secessione;
  - un'unificazione;
  - un'incorporazione dinastica;
  - lo strumento sviluppatore.

## 2. Modulo `src/sim/territory.{hpp,cpp}` (nuovo)

### 2.1 Cronologia

- **Strutture** (in `simulation.hpp`): `TerritorialEvent` contiene:
  - id, giorno, tipo, categoria;
  - causa, trattato, fonte, evento politico;
  - perdenti, beneficiario;
  - la lista dei `TerritorialChange` (provincia, campo owner/controller/capitale, da, a).

  Gli eventi stanno in `TerritoryState::events`, con un tetto di 20 000 voci: oltre il tetto le più vecchie escono.
- **Categorie**: militare, diplomatica, politica, amministrativa, dinastica.
- **`TerritoryScope`** (RAII):
  - tutte le modifiche registrate con `record_province_change` mentre è aperto si uniscono in **un solo evento**;
  - uno scope aperto dentro un altro si unisce a quello esterno;
  - un evento vuoto viene scartato alla chiusura.
- **`note_territorial_change`**:
  - viene chiamato da `record_province_change`, che resta il punto unico di registrazione già esistente;
  - senza uno scope aperto crea un evento proprio, con il tipo dedotto: occupazione, controllo ribelle, liberazione,
    ritiro ribelle o trasferimento.
- **`note_capital_move`** registra lo spostamento della capitale nella cronologia.
- **Letture**: `territorial_events_of_province` e `territorial_events_of_state` restituiscono gli eventi dal più recente,
  con un limite.

### 2.2 Trasferimenti di sovranità (P1, P2)

`transfer_provinces(TransferRequest)` funziona in quattro passi.

1. **Valida** con `validate_transfer`, che rifiuta:
   - una richiesta vuota;
   - un beneficiario sconosciuto o dissolto;
   - province sconosciute o ripetute.

   Una provincia già del beneficiario non è un errore: non si sposta.
2. **Applica tutto o niente**: un'istantanea dello stato viene ripristinata se scatta un'eccezione.
3. **In un solo evento** registra:
   - i proprietari;
   - il controllo: di regola il nuovo proprietario tiene ciò che riceve; con `keep_foreign_enemy`, un terzo in guerra
     con lui mantiene la sua occupazione, che è la regola di ED-3.3;
   - le occupazioni;
   - `taken_from`;
   - `ceded_from` (`CessionMark` Clear, Record o Keep);
   - le rivendicazioni del beneficiario ottenute, chiuse come «risolte»;
   - `ever_held` dei perdenti;
   - il segnale `changes.owners` per la mappa.
4. **Sposta le capitali**: un perdente la cui capitale è tra le province cedute ne riceve un'altra con
   `relocate_capital`, cioè la sua provincia più sviluppata.

Gli eserciti non vengono toccati: quelli rimasti in terra non più del loro lato tornano a casa con il ritorno forzato
già esistente. Ora quel ritorno reagisce anche a un cambio di proprietà (P6, `military.cpp`).

**Chiamanti convertiti.** Prima erano tre implementazioni diverse.

| Chiamante | File | Tipo | Categoria | Note |
|---|---|---|---|---|
| `transfer_province` (paci, annessioni) | `war_peace.cpp` | cessione / annessione | diplomatica | `Record`, trattato «pace tra X e Y (data)»; l'annessione è un solo evento |
| `move_province` (fondazioni, secessioni) | `state_formation.cpp` | dall'origine | politica | `keep_foreign_enemy`, `Clear`, capitali gestite da ED-3.3 |
| `commit_founding` / unificazione | `state_formation.cpp` | — | politica | scope con l'id dell'evento politico |
| `incorporate` | `succession.cpp` | incorporazione | dinastica | `Keep`, capitali gestite dalla successione |
| `change_owner` (F3 + Maiusc+clic, script `owner`) | `app/politics_ui.cpp` | sviluppatore | amministrativa | P7 |
| ripristino araldico | `app/editor_mode.cpp` | sviluppatore | amministrativa | solo script |

### 2.3 Rivendicazioni (P3)

`ClaimRecord` contiene: id, rivendicante, provincia, origine, motivazione, creazione, scadenza (facoltativa), stato
(attiva, risolta, scaduta, nulla) e risoluzione.

- **`add_claim`** rifiuta:
  - una provincia o uno Stato sconosciuti;
  - uno Stato dissolto;
  - il proprietario stesso;
  - un'origine o una motivazione vuote;
  - una scadenza già passata;
  - un duplicato.
- **`end_claim`, `void_claims_of`, `expire_claims`** chiudono le rivendicazioni.
- **Sistema mensile «territory»**: è il primo dei sistemi mensili e fa scadere le rivendicazioni.
- **Origini registrate**:
  - «scenario», le rivendicazioni del 1444 al primo giorno;
  - «registro», le rivendicazioni trovate in un salvataggio successivo;
  - «fondazione», le province contese di uno Stato nato in partita.
- **Una rivendicazione non cambia mai la proprietà**: viene risolta solo da un trasferimento.
- **Stato dissolto**: tutte le sue rivendicazioni diventano nulle.

### 2.4 Stato territoriale (P8)

`territorial_status` deriva questi stati:

- nazionale, occupata, ribelle, senza Stato;
- più i flag conteso e autonomo. «Autonomo» viene da `local_authority` dello scenario oppure da un'autonomia concessa
  in ED-3.2.

`territory_summary` conta: province possedute, tenute da altri, occupazioni proprie, rivendicazioni, contese da altri.

### 2.5 Continuità (P5)

`territory_shape` e `territory_shapes` usano le **adiacenze terrestri reali** della mappa
(`WorldMap::provinces[].neighbors`) e il contatto con le zone di mare. Calcolano:

- le parti di territorio, con la parte della capitale per prima;
- le exclavi;
- le enclavi: una parte senza costa i cui vicini terrestri appartengono tutti a un solo altro Stato.

La continuità è informazione, mai una condizione: uno Stato non contiguo esiste lo stesso. Non è stata inventata
nessuna adiacenza.

### 2.6 Invarianti territoriali (`check_territory`, chiamato da `check_invariants`)

1. Nessun evento resta aperto fuori da uno scope.
2. Gli id degli eventi sono validi e non ripetuti.
3. Nessun evento nomina una provincia inesistente.
4. L'ultimo proprietario registrato nella cronologia coincide con il proprietario attuale.
5. Nessuna capitale è inesistente.
6. Nessuna capitale è passata a un altro Stato senza un trasferimento.
7. Gli id delle rivendicazioni sono validi e non ripetuti; nessuna rivendicazione attiva è registrata due volte.
8. Ogni rivendicazione attiva compare in `ProvinceState::claims` di una provincia esistente.
9. Ogni voce di `ProvinceState::claims` ha una rivendicazione attiva (nessuna rivendicazione senza provenienza).
10. Nessun proprietario rivendica la propria provincia.
11. Nessuno Stato dissolto rivendica province; uno Stato dissolto non possiede province (invariante già esistente).
12. L'occupazione non cambia il proprietario: verificata dai test di campagna (sezione 6), non da `check_territory`.

Le invarianti 1–11 sono controllate da `check_territory`.

L'ordine cronologico per giorno **non** è un'invariante: i giorni seriali prima del 1970 sono negativi e gli eventi
importati dalla migrazione hanno giorni storici. L'ordine è garantito dagli id.

### 2.7 Sistema e migrazione

- **`build_territory`** è idempotente:
  - registra le rivendicazioni presenti nelle province;
  - se non c'è cronologia, la ricostruisce da `province_history`, con fonte «migration»;
  - annulla le voci non più coerenti.
- **`install_territory`** viene chiamato per primo in `install_engine_systems`; i nomi canonici dei sistemi passano a 34.

## 3. Modifiche motivate in `src/sim/` fuori dal nuovo modulo

| File | Modifica | Motivo |
|---|---|---|
| `simulation.hpp` | strutture `TerritorialChange`, `TerritorialEvent`, `ClaimRecord`, `TerritoryState`; `GameState::territory` | dati della fase |
| `simulation.cpp` | `record_province_change` chiama `note_territorial_change` | un solo punto di registrazione, nessun chiamante dimenticato |
| `state_formation.{hpp,cpp}` | `move_province` usa `transfer_provinces`; scope in fondazione e unificazione; `relocate_capital` registra lo spostamento; rivendicazioni «fondazione» con `add_claim`; dissoluzione con `void_claims_of` | P1, P2, P3 |
| `war_peace.cpp` | `transfer_province` usa `transfer_provinces`; annessione in un solo evento | P1 |
| `succession.cpp` | `incorporate` usa `transfer_provinces` | P1 |
| `military.cpp` | scope «controllo restituito» in `make_peace`; `time_to_look_for_a_way` reagisce anche a «owner» | P4, P6 |
| `rebellion.cpp` | scope «ritiro ribelle» in `return_provinces` | P4 |
| `engine.cpp` | installazione di «territory» | sistema mensile |
| `invariants.cpp` | chiama `check_territory` | invarianti |
| `save.{hpp,cpp}` | formato 32, blocco «territory», migrazione 31→32 | salvataggi |

Nessuna regola di guerra, economia, IA, diplomazia, successione o formazione degli Stati è stata cambiata: i
chiamanti fanno le stesse cose di prima attraverso un unico percorso. Le differenze di comportamento volute sono:

- la capitale di un perdente di trattato si sposta;
- l'esercito in una provincia ceduta torna a casa subito, invece di aspettare il secondo giorno del mese;
- il beneficiario tiene ciò che riceve anche nel percorso di incorporazione;
- uno Stato annesso prima del suo primo passaggio mensile viene ora riconosciuto come «senza territorio»
  (`ever_held`).

## 4. Interfaccia

- **Pannello provincia** (`game/province_view.cpp`), sezione territorio:
  - riga «Stato territoriale»;
  - rivendicazioni con origine e data;
  - gli ultimi 4 mutamenti, con data, tipo, «da X a Y» oppure «controllo a …»;
  - «nessuno in questa partita» se non ce ne sono.
- **Scheda «Territorio»** dello Stato (`game/state_card.{hpp,cpp}`, `add_territory_tab`, dopo «Stato»):
  - «Sovranità e controllo»: possedute, occupate da altri, occupazioni sue, rivendicazioni, contese da altri, capitale;
  - «Continuità territoriale»: parti, exclavi ed enclavi;
  - «Mutamenti territoriali recenti»: 8 righe.

  La capitale spostata in partita mostra il nome della provincia sulla mappa.
- **Mappa**:
  - i bordi e il tratteggio di occupazione erano già dinamici;
  - `changes.owners` ricolora la mappa dopo un trasferimento;
  - dopo comandi di script fuori da un avanzamento si chiama `apply_mode`.
- **Script** (`app/editor_mode.cpp`): `territory war|occupy|cede|annex|claim|show (TAG|last)|print`. Chiama le funzioni
  reali della simulazione (`declare_war`, occupazione via `controller` + `record_province_change`, `transfer_provinces`,
  `add_claim`) ed è usato per gli scenari forzati degli screenshot.
- **Non fatto**: una modalità mappa delle rivendicazioni (facoltativa nel brief).

## 5. Salvataggi

- `kSaveFormat` passa da 31 a **32**.
- Nuovo blocco «territory»: eventi, rivendicazioni, contatori.
- **Migrazione 31→32 esplicita**: il blocco manca; all'installazione `build_territory` registra le rivendicazioni
  presenti e ricostruisce la cronologia da `province_history` (fonte «migration»).
- Test `AFormat31SaveIsMigrated` e `ASaveKeepsTheChronologyAndTheClaimsWithoutDuplicates`.
- I salvataggi dell'utente non sono stati né letti né toccati: tutte le prove hanno usato cartelle temporanee
  (`--saves`).

## 6. Test

### 6.1 Suite complete

Le due suite sono state eseguite in sequenza, prima CI e poi Release, mai in parallelo. Registri:
`build/ed35_ci_3.txt` e `build/ed35_rel.txt`.

| Suite | Passati | Falliti | Saltati |
|---|---|---|---|
| CI (`build/ci`, clang, `-Werror`) | 1639 | 0 | 6 |
| Release (`build/release`) | 1639 | 0 | 6 |

I 6 saltati sono i 5 benchmark (Territory, Heraldry, StateFormation, Rebellion, RebellionBalance), che girano solo
con la loro variabile d'ambiente, e il test GRIB, che richiede un file ERA5.

Un primo giro CI completo (`build/ed35_ci_2.txt`) aveva dato **3 fallimenti**, corretti prima del giro valido:

- `EngineComposition.NoSystemOfTheEngineIsLeftOutOfTheCanonicalList`: il conteggio dei sistemi passa da 33 a 34
  per il nuovo sistema «territory». Il test è stato aggiornato.
- `SavePersistence.ACapitalMovedInPlaySurvivesTheSave`: il test spostava la capitale su un id inventato
  («moved_there»), che la nuova invariante «capitale inesistente» rifiuta. Ora la sposta su un'altra provincia reale
  dello Stato; lo scopo del test non cambia.
- `StateFormation.S48_InvariantsAfterAComplexSequence`: uno Stato annesso e in esilio teneva la capitale nella
  provincia ceduta. L'aiutante del test annette scrivendo direttamente il proprietario. Nel percorso reale
  `relocate_capital` svuota la capitale di uno Stato rimasto senza province. L'invariante ora salta gli Stati senza
  territorio, che non hanno un'altra provincia a cui dare la capitale.

Dopo le correzioni del benchmark (sezione 7), che è nello stesso eseguibile ma viene saltato senza variabile, la
build CI è stata rifatta senza avvisi. Le suite complete **non** sono state rieseguite dopo quella modifica, che tocca
solo `tests/bench_territory.cpp`.

### 6.2 Test territoriali (`tests/test_territory.cpp`, 26 test, tutti passati in CI e in Release)

| Sezione del brief | Test |
|---|---|
| 19.1 occupazione e controllo | `OccupationNeverChangesTheOwner`, `AnOrdinaryCampaignChangesOwnersOnlyByLegitimateOperations` |
| 19.2 trasferimenti | `AnInvalidTransferChangesNothing`, `AMultiProvinceCessionIsOneAtomicEvent`, `AProvinceAlreadyOwnedMovesNothing`, `AForeignEnemyKeepsWhatItOccupiesUnderTheRuleOfStateFormation`, `ArmiesAreNeitherDeletedNorTeleportedAndGoHome` |
| 19.3 capitali | `ACededCapitalMovesAndIsRecorded`, `AnOccupiedCapitalStays`, `ACapitalLostWithoutTransferBreaksAnInvariant` |
| 19.4 annessione, ED-3.3, ED-3.4 | `AnAnnexedStateGoesIntoExileNotIntoNothing`, `ABorderChangeDoesNotCreateNewArms` |
| 19.5 rivendicazioni | `ScenarioClaimsAreRecordedWithTheirOrigin`, `ClaimsAreValidatedAndNeverChangeOwnership`, `AClaimObtainedIsResolved`, `ClaimsExpireMonthlyAndEndWithTheirState`, `AForgedClaimBreaksAnInvariant` |
| 19.6 stati e continuità | `StatusesAreDerived`, `ContinuityFollowsTheRealLandBorders`, `AnEnclaveIsSurroundedByOneStateWithoutCoast` |
| 19.7 cronologia | `ScopesGroupChangesAndDropEmptyEvents`, `TheChronologyReadsByProvinceAndByState`, `TheChronologyAgreesWithTheProvinces` |
| 19.8 salvataggi e determinismo | `ASaveKeepsTheChronologyAndTheClaimsWithoutDuplicates`, `AFormat31SaveIsMigrated`, `TwoRunsWriteTheSameChronology` |

### 6.3 Regressione

Tutte le suite preesistenti passano, comprese quelle di ED-3.2, ED-3.2B, ED-3.3 e ED-3.4 (formazione degli Stati,
ribellioni, araldica, salvataggi, composizione del motore), con le due modifiche ai test descritte in 6.1.

### 6.4 Simulazione, stress e determinismo

Tutti eseguiti dal benchmark in Release (sezione 7).

- **Campagna ordinaria di 10 anni**, due giri con lo stesso seme. Risultati in ciascun giro:
  - 265 eventi territoriali: 148 occupazioni, 66 liberazioni, 30 cessioni, 20 restituzioni di controllo a fine
    guerra, 1 liberazione di Stato;
  - 31 cambi di proprietà, tutti dentro operazioni legittime;
  - 314 rivendicazioni registrate;
  - **0 violazioni** delle invarianti;
  - checksum **uguali** tra i due giri (5359834701016100715).
- **Stress**:
  - 45 Stati nati in partita (coppie di province confinanti di 12 Stati), poi un anno di motore: 0 violazioni;
  - la cronologia portata al tetto di 20 000 eventi: letture e invarianti misurate su quella cronologia, 0 violazioni.
- **Determinismo**: oltre ai due giri della campagna, il test `TwoRunsWriteTheSameChronology` confronta due
  esecuzioni.
- **Salvataggi**:
  - andata e ritorno senza duplicati;
  - migrazione dal formato 31;
  - smoke test nel gioco vero con una cartella temporanea.

## 7. Prestazioni

`tests/bench_territory.cpp`, eseguito in Release con `AETERNUM_ED35_BENCH`. I risultati sono in
`docs/reports/phase-ed-3.5/bench_ed35.json`; per la campagna si confronta il secondo giro.

| Misura | Valore |
|---|---|
| Occupazione (controllore + evento) | 0,46 µs ciascuna |
| Cessione di una provincia (`transfer_provinces`) | 1,6 µs |
| Trasferimento di 20 province in un evento | 17 µs |
| Forma di uno Stato (CAS) | 172 µs |
| Forme di tutti i 259 Stati con territorio | 2,0 ms |
| Forme dopo 45 secessioni | 3,3 ms |
| Lettura della cronologia (20 000 eventi) | 1,05 µs ciascuna |
| Invarianti con la cronologia piena | 7,2 ms |
| Aggiornamento dei confini della mappa (`PoliticalMap::set_owner`) | 1,29 ms per provincia |
| 45 fondazioni di Stati (ED-3.3 completo) | 1,49 s in tutto |
| Un anno di motore dopo 45 secessioni | 3,4 s |
| Campagna di 10 anni (giro 1 / giro 2) | 29 251 ms / **28 758 ms** |

**Osservazioni**:

- **Costo della campagna**: rispetto alla campagna di 10 anni di ED-3.4 (28 068 ms con araldica, secondo giro),
  il secondo giro costa il 2,5% in più.
  - Non è un confronto A/B: non esiste un modo per spegnere il sistema territoriale, e i due numeri vengono da sessioni
    diverse con la stessa macchina.
  - La differenza è vicina al rumore osservato in ED-3.4 (±2%).
  - Il sistema mensile fa solo scadere le rivendicazioni; il costo per evento è sotto i 2 µs.
- **Forme**:
  - la forma di un solo Stato costa più di quanto suggerirebbe il tempo per tutti gli Stati, perché ogni chiamata
    ricostruisce l'indice della mappa;
  - il costo nella scheda «Territorio» non è stato misurato a parte nel gioco.
- **Scenario 1444**: 57 exclavi e 2 enclavi, sulle adiacenze reali (dato, non corretto).
- **Correzioni del benchmark prima del giro valido**:
  - usava «ARA» per l'Aragona, ma nei dati del 1444 la sigla è COR, e il trasferimento veniva giustamente rifiutato;
  - lo stress fondava Stati di una sola provincia, rifiutati da ED-3.3, che ne chiede almeno 2: ora usa coppie di
    province confinanti.

## 8. Screenshot

Presi dal **gioco vero** (`build/ci/bin/aeternum.exe`, finestra nascosta, `--saves` in una cartella temporanea,
`--no-audio --no-preferences`), con lo script `artifacts/phase-ed-3.5/sessione_territorio.txt` e il registro
`sessione_territorio.log`. I casi marcati **FORZATO** sono stati provocati con il comando di script `territory`, che
chiama le funzioni reali della simulazione: non sono stati raggiunti giocando. Tutti i 13 file sono stati aperti e
controllati a vista.

| File (`artifacts/phase-ed-3.5/screenshots/`) | Contenuto |
|---|---|
| `01_mappa_politica_iberia_1444.png` | mappa politica iniziale |
| `02_rivendicazione_dello_scenario_gironde.png` | rivendicazione dello scenario, origine «scenario» |
| `03_autorita_locale_bologna.png` | stato autonomo (autorità locale) |
| `04_occupazione_sulla_mappa_FORZATO.png` | tratteggio di occupazione |
| `05_provincia_occupata_FORZATO.png` | pannello: «occupata da …», proprietario invariato |
| `06_provincia_ceduta_cronologia_FORZATO.png` | cessione con la sua cronologia |
| `07_capitale_ceduta_scheda_stato_FORZATO.png` | capitale ceduta, nuova capitale Asturie |
| `08_exclave_continuita_FORZATO.png` | exclave (Gironda) nella scheda «Territorio» |
| `09_rivendicazione_registrata_FORZATO.png` | rivendicazione registrata su Huelva |
| `10_provincia_annessa_FORZATO.png` | Navarra annessa (pannello provincia) |
| `11_stato_nato_da_secessione_FORZATO.png` | Stato nato da secessione, cronologia «politica» |
| `12_cronologia_territoriale_castiglia_FORZATO.png` | cronologia della Castiglia |
| `13_mappa_politica_dopo_i_mutamenti_FORZATO.png` | mappa dopo tutti i mutamenti |

**Smoke test** (`smoke_territorio.txt` / `.log`): lo strumento proprietario registra un evento; salvataggio e
caricamento in una cartella temporanea lo conservano.

**Difetti trovati con gli screenshot e corretti**:

- la freccia «→» resa come «?»;
- il tratteggio e i bordi non aggiornati dopo i comandi di script;
- il nome della capitale «Esp Asturias»;
- etichette troncate;
- `close province` che non chiudeva il pannello.

## 9. Compatibilità

- Salvataggi dal formato 31 (ED-3.4) in giù: si caricano attraverso la catena di migrazioni, fino al 31→32.
- Un salvataggio di formato 32 non si apre con una versione precedente: «scritto da una versione più recente».
- **Determinismo**:
  - la cronologia non entra nel checksum, come `province_history`;
  - due esecuzioni uguali scrivono la stessa cronologia (test `TwoRunsWriteTheSameChronology`);
  - due giri di campagna nel benchmark danno lo stesso checksum.
- Nessuna dipendenza esterna aggiunta; nessun framework UI.

## 10. Riserve

**Bloccanti**: nessuna nota.

**Importanti**:

- Le province occupate continuano a versare le tasse al proprietario. È una regola esistente dell'economia,
  documentata e non cambiata. L'occupazione riduce già la produzione di beni e blocca gli investimenti.
- L'IA usa le rivendicazioni e `ceded_from` per gli obiettivi di guerra, ma **non** la continuità o le exclavi.
- Nessuna partita è stata giocata a mano: gli screenshot dei mutamenti sono forzati da script.

**Minori**:

- Gli Stati dinamici di ED-3.3 ricevono nomi derivati dagli id delle province («Repubblica di Esp Navarra»).
  Il problema è precedente, non corretto qui.
- La barra superiore mostra il nome derivato della capitale. Problema precedente.
- Il pannello nazionale non si apre per uno Stato senza territorio. Limite precedente; lo screenshot 10 mostra il
  pannello provincia.
- Tetto di 20 000 eventi: in una partita lunghissima i più vecchi escono dalla cronologia, mentre `province_history`
  resta.
- Le rivendicazioni con scadenza si creano solo dall'API (nessuna regola di gioco le genera ancora).
- Modalità mappa delle rivendicazioni non realizzata.

**Future**:

- Rivendicazioni fabbricate e regole di creazione e decadenza.
- Peso della continuità nella diplomazia e nell'IA.
- Effetto economico dell'occupazione sulle tasse.

## 11. API pronte per ED-3.6

- `transfer_provinces` / `validate_transfer`: ogni nuovo modo di cambiare proprietà deve passare di qui.
- `TerritoryScope`: per raggruppare in un evento le operazioni composte.
- `add_claim`, `end_claim`, `void_claims_of`, `expire_claims`, con `expires`.
- `territorial_events_of_province` / `_of_state`; `territorial_status`; `territory_summary`; `territory_shape(s)`.
