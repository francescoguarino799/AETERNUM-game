# ED-3.5 — Audit dell'architettura territoriale

Audit eseguito il 4 dicembre 2026 sul repository locale, prima di modificare il codice. I nomi sono quelli
effettivamente presenti nel codice.

## 1. Architettura territoriale attuale

### Dati di base (statici)

- **Province**: 2.934 nello scenario `world_1444`, con id testuali stabili (`savoia`, `torino`, …). Non esistono
  province dinamiche: il gioco non crea né cancella province.
- **Geografia**: `world::WorldMap` (file `.aegeo`) contiene forme, adiacenze terrestri e marittime e regioni
  (`region` della nazione). `sim::MovementGraph::from_world` è il grafo **delle sole adiacenze terrestri** delle
  province: è la base giusta per calcolare la continuità.
- **Regioni**: esistono come attributo della nazione (`Nation::region`, per esempio `europe/italia`) e come gruppi
  geografici della mappa. Non c'è proprietà politica di una regione.

### Stato politico (dinamico) — `world::ProvinceState` (`src/world/campaign.hpp`), dentro `GameState::campaign`

| Campo | Significato | Note |
|---|---|---|
| `owner` | sovranità (sigla) | un solo valore: la duplicazione della proprietà è impossibile per costruzione |
| `controller` | controllo di fatto; vuoto = il proprietario | può essere uno Stato o il *lato* di un movimento ribelle (ED-3.2) |
| `local_authority` | potere locale sotto il proprietario (dati dello scenario, 20 province) | mai modificato in partita |
| `claims` | sigle che rivendicano la provincia (241 province nello scenario) | **nessuna origine, data, motivazione né scadenza** |

Altre strutture territoriali in `GameState` (`src/sim/simulation.hpp`):

- `taken_from` (provincia → a chi è stata presa militarmente) e `ceded_from` (provincia → chi l'ha ceduta per
  trattato, l'ultima volta);
- `occupations` (occupazioni e assedi in corso, `Occupation`);
- `province_history` (`ProvinceTimeline`: al massimo **96** cambiamenti per provincia, di tipo `owner`, `controller`
  o `development`, **senza causa, categoria, trattato né evento politico**);
- `Nation::capital` / `capital_name` / `capital_note`;
- `identities` (ED-3.3: `StateIdentity` con `dissolved`, `landless_since`, `dynamic`, …).

## 2. File e componenti interessati

| Area | File | Cosa fa con il territorio |
|---|---|---|
| Occupazione e assedi | `src/sim/military.cpp` (~r. 700–730) | cambia **solo il controllore** (mai la proprietà); registra il cambiamento nella cronologia della provincia |
| Pace bianca | `src/sim/military.cpp` `make_peace` | restituisce il controllo, mai la proprietà |
| Trattati di pace | `src/sim/war_peace.cpp` `transfer_province` | cambia la proprietà, azzera il controllo, **sposta la capitale** (la provincia più sviluppata) |
| Fondazione, frammentazione, unificazione, restaurazione | `src/sim/state_formation.cpp` `move_province` | cambia la proprietà, lascia il controllo a un nemico in guerra con il nuovo proprietario, **non** tocca la capitale (lo fa `relocate_capital`, chiamata a parte) |
| Incorporazione di un'unione personale | `src/sim/succession.cpp` `incorporate` | cambia la proprietà con un terzo codice proprio |
| Ribelli | `src/sim/rebellion.cpp` | controllo del lato ribelle; restituzione con `return_provinces`; fusione dei movimenti |
| Obiettivi di guerra | `src/sim/war_goals.cpp`, `war_peace.cpp` | leggono `claims` e `ceded_from` |
| Invarianti | `src/sim/invariants.cpp` | proprietari e controllori esistenti e non dissolti; capitale propria **solo per gli Stati dinamici**; controllo senza guerra |
| Mappa | `src/game/political_map.*`, `render` | colore dal proprietario; tratteggio di occupazione nello shader (controllore ≠ proprietario); parti contigue calcolate **sulla mappa disegnata** (`PoliticalMap::parts`) |
| UI | `src/game/province_view.cpp`, `state_card.cpp` | proprietario, controllore e rivendicazioni (solo sigle); «Territorio discontinuo» nella scheda |
| Strumento sviluppatore | `src/app/politics_ui.cpp` `change_owner` (F3 + Maiusc+clic, comando di script `owner`) | **scrive la proprietà scavalcando la simulazione**: nessuna cronologia, nessuna capitale |
| Salvataggi | `src/sim/save.cpp` (formato 31) | proprietario, controllore e (dal formato 30) rivendicazioni per provincia; `province_history` |

## 3. Problemi rilevati

| # | Problema | Gravità |
|---|---|---|
| P1 | **Tre implementazioni diverse** del passaggio di proprietà (`transfer_province`, `move_province`, `incorporate`), con regole diverse per controllo e capitale | importante |
| P2 | **Capitali**: `move_province` e `incorporate` non spostano la capitale dello Stato cedente; l'invariante della capitale vale solo per gli Stati dinamici. Nello scenario 4 nazioni hanno già la capitale in una provincia non loro (dati del 1444, da documentare, non da correggere) | importante |
| P3 | **Rivendicazioni senza metadati**: nessuna origine, data, motivazione, stato o risoluzione; una rivendicazione ottenuta (il rivendicante diventa proprietario) resta nell'elenco | importante |
| P4 | **Cronologia territoriale povera**: 96 voci per provincia, senza causa, categoria (militare, diplomatica, politica, amministrativa, dinastica), trattato né evento politico; non c'è una cronologia per Stato | importante |
| P5 | **Continuità territoriale** solo nel livello di presentazione (forme della mappa): la simulazione e l'IA non la conoscono; nessuna nozione di enclave o exclave | minore |
| P6 | **Ritorno forzato degli eserciti** dopo una cessione: `time_to_look_for_a_way` reagisce subito solo a un cambio di *controllore*, non di proprietà; un esercito rimasto in una provincia ceduta aspetta il giorno 2 del mese | minore |
| P7 | **Strumento sviluppatore** che scrive la proprietà senza passare dalla simulazione | minore |
| P8 | **Stato territoriale** (nazionale, occupato, conteso, autonomo, ribelle, senza Stato) mai esplicitato in un punto solo | minore |

**Verificato e corretto già prima di ED-3.5**:
- l'occupazione non cambia mai la proprietà (`military.cpp`);
- la pace bianca restituisce il controllo;
- uno Stato dissolto non può possedere province (invariante);
- un lato ribelle finito restituisce le sue province (`return_provinces`);
- uno Stato rimasto senza territorio va in esilio o resta senza territorio, ma non si dissolve da solo
  (`note_landless`).

## 4. Sistemi già riutilizzabili

- `ProvinceState::owner/controller/claims` come fonte unica della verità (nessuna struttura parallela).
- `record_province_change`: tutti i cambiamenti di proprietà e controllo passano già di lì, quindi è il punto naturale
  per una cronologia strutturata.
- `relocate_capital` (ED-3.3) e la regola delle capitali dei trattati.
- `found_state`, `fragment_state`, `unify_states`, `restore_state`, `dissolve_state` (ED-3.3): non vanno duplicati.
- Il ritorno forzato degli eserciti (`in_forced_return` / `order_return`, P1.2.3): è la regola esplicita già esistente
  per eserciti rimasti in terra altrui.
- `MovementGraph` (adiacenze terrestri reali) per la continuità.
- `s.changes.owners`: segnala alla mappa di ricolorare.

## 5. Modifiche necessarie

1. **Un solo punto di trasferimento** (`sim/territory.*`): `transfer_provinces` con validazione preventiva,
   applicazione e rollback. Usa la regola di controllo di ED-3.3 e la regola delle capitali dei trattati per lo Stato
   cedente, emette l'evento territoriale e chiude le rivendicazioni ottenute. Le tre implementazioni esistenti ne
   usano il nucleo comune.
2. **Cronologia territoriale strutturata** per evento (id, tipo, categoria, data, province, proprietari e controllori
   prima e dopo, Stati, causa, trattato o evento politico, provenienza), alimentata da `record_province_change` con
   un contesto impostato da chi fa il cambiamento.
3. **Registro delle rivendicazioni** con origine, date, motivazione, stato e risoluzione, sincronizzato con
   `ProvinceState::claims` (che resta l'indice usato da guerre e diplomazia).
4. **Continuità**: componenti, exclave ed enclave calcolate sul grafo terrestre.
5. **Capitale propria per ogni Stato** che possiede territorio (invariante esteso), con le eccezioni dello scenario
   documentate.
6. Correzione di P6 e P7.
7. **UI**: stato territoriale, rivendicazioni con origine e cronologia nel pannello provincia; sezione territoriale e
   cronologia nella scheda Stato.
8. **Salvataggio** della cronologia e del registro delle rivendicazioni (nuovo formato, con migrazione).

## 6. Rischi di regressione

- I checksum delle campagne esistenti, se cambia una regola che decide qualcosa (capitali, controllo, ritorno degli
  eserciti). La cronologia e i metadati delle rivendicazioni non devono entrare nel checksum.
- I test che leggono `province_history` o le rivendicazioni.
- Le prestazioni: un calcolo di continuità per ogni Stato ogni giorno sarebbe costoso, quindi va fatto su richiesta.
- I salvataggi: la migrazione deve ricostruire in modo deterministico ciò che manca.

## 7. Strategia implementativa

Nessun sistema parallelo: il modulo `sim/territory` è un servizio sopra `ProvinceState`, non un secondo registro dei
proprietari. Ordine dei lavori:
1. struttura dati e API;
2. aggancio a `record_province_change`;
3. conversione dei tre trasferimenti;
4. rivendicazioni;
5. continuità;
6. invarianti;
7. salvataggio;
8. UI e mappa;
9. test, stress e benchmark.

Ogni modifica a `src/sim/` è motivata nel rapporto finale `docs/reports/ED_3_5_TERRITORIAL_REPORT.md`.
