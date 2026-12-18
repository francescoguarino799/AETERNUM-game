# ED-3.7 — Audit della memoria storica

Data: 4 dicembre 2026. Brief: «AETERNUM — ED-3.7 — Memoria storica e cronologia mondiale».
Audit del codice reale (formato di salvataggio 33, dopo ED-3.6) prima di ogni modifica. Nessun file sorgente è stato
toccato per scriverlo.

## 1. Registri storici esistenti

| Registro | Dove | Struttura | Limite | Salvato |
|---|---|---|---|---|
| Eventi politici | `GameState::political_events` (`PoliticalEvent`), unico punto di scrittura `record_political_event` (`sim/political_events.hpp`) | strutturato: id, giorno, Stato, tipo, prima/dopo di governo, regime, dinastia, sovrano, nome, ideologia; causa, conseguenze; movimento e conflitto (ED-3.2); predecessore, successori, province, capitali, fonte, esito (ED-3.3) | **nessuno** | sì |
| Cronologia territoriale | `GameState::territory.events` (`TerritorialEvent`, ED-3.5), scritta da `push_event` dentro `TerritoryScope` o da `note_territorial_change` | strutturato: tipo, categoria, Stato, destinatario, causa, trattato, evento politico, fonte, capitali, cambi per provincia (proprietario e controllore prima/dopo) | **20 000** (i più vecchi escono) | sì |
| Rivendicazioni | `territory.claims` (`ClaimRecord`) | origine, date, scadenza, stato, risoluzione | nessuno | sì |
| Storia delle province | `province_history` (`ProvinceChange`) | sviluppo e controllore, per provincia | **96 per provincia** | sì |
| Trattati in vigore / archivio | `treaties`, `diplomacy.archive` (ED-3.6) | tipo, parti, date, stato, motivo, causa, fonte, clausole | archivio **5000** | sì |
| Violazioni | `diplomacy.violations` | trattato, clausola, autore, vittima, evento, conseguenze | **5000** | sì |
| Cronologia del riconoscimento | `diplomacy.recognitions` | chi, di chi, tipo, causa, fonte, trattato, evento politico | **5000** | sì |
| Storia diplomatica | `diplomatic_history` (`DiploRecord`) | giorno, tipo, coppia, **testo libero** | nessuno | sì |
| Araldica | `heraldry.versions` / `identities` / `tenures` (ED-3.4), scritte da `adopt()` (`heraldry_evolution.cpp`) | versione permanente, identità, Stato, adozione, fine, **provenienza** (historical, reconstruction, original, provisional, derived, restored), asset o composizione | nessuno | sì |
| Nomi degli Stati | `StateIdentity::names` (`StateName`) | dal giorno, ufficiale, breve, titolo, causa | nessuno | sì |
| Crisi economiche | `GameState::crises` (`Crisis`) | id, tipo (supply, financial, commercial, monetary), soggetto, causa, inizio, fine, stato | nessuno | sì |
| Guerre in corso | `war_records` (`WarRecord`) | coppia, obiettivo, province, inizio, battaglie, perdite | **cancellata a fine guerra**, nessun id | sì (solo in corso) |
| Battaglie in corso | `battles` (`Battle`) | provincia, parti, eserciti, inizio, perdite, uomini impegnati | **cancellata alla fine** | sì (solo in corso) |
| Statistiche di guerra | `WarStats` (`war_stats.hpp`) | fine, vincitore, clausole | solo laboratorio, non salvato | no |
| Diario | `GameState::log` (`LogEntry`) | giorno, tipo, soggetto, **testo** | nessuno | sì |
| Telemetria | `decision_telemetry` | decisioni dell'IA | solo laboratorio | no |

`PoliticalEvent` è già dichiarato nel codice come «la base della cronologia mondiale della fase 3.7».

## 2. Eventi realmente disponibili e punti di generazione

| Ambito | Eventi | Punto di generazione |
|---|---|---|
| Politica (3.1) | government, regime, succession, dynasty_extinct, rename, ideology, institution | `politics.cpp` (4), `dynasty.cpp` (2), `statehood.cpp` (3) → `record_political_event` |
| Ribellioni (ED-3.2) | movement_*, insurrection, rebel_army, civil_war, rebel_battle, province_taken/retaken, negotiation, concession, repression, amnesty, autonomy, arrest, stalemate, government_victory, rebel_victory, compromise, movement_reactivated | `rebellion.cpp` → `record_political_event` |
| Stati dinamici (ED-3.3) | state_founded, independence, secession, territory_lost, exile, state_dissolved, successor, unification, absorbed, annexation, restoration, capital_moved, recognition, recognition_refused, independence_war | `state_formation.cpp` → `record_political_event` |
| Territorio (ED-3.5) | cession, annexation, independence, secession, fragmentation, unification, restoration, incorporation, occupation, liberation, rebel_control, control_returned, rebel_withdrawal, capital_moved, transfer | `territory.cpp` (`push_event`: dentro `TerritoryScope`, fuori scope da `note_territorial_change`) |
| Diplomazia (ED-3.6) | firma e fine dei trattati (alleanza, patto, accesso, garanzia, matrimonio, pace, accordi commerciali, embargo), violazioni, riconoscimenti | `treaties.cpp`: `sign_treaty`, `end_treaty`, `record_violation`, `note_recognition` |
| Araldica (ED-3.4) | nuova versione (regime, dinastia, fondazione, restaurazione, successione) | `heraldry_evolution.cpp` `adopt()` |
| Guerra | dichiarazione, ingresso degli alleati, pace bianca, trattato, fine per dissoluzione | relazione «war» in `campaign.relations`: aggiunta da `declare_war` (`military.cpp`), alleati (`diplomacy.cpp`), garanzie (`treaties.cpp`), indipendenza (`state_formation.cpp`), obiettivi (`war_goals.cpp`); tolta da `make_peace`, `apply_treaty` (`war_peace.cpp`), dissoluzione, `war_goals.cpp`. **Nessun evento strutturato**: solo il testo del diario |
| Battaglie | fine di una battaglia con vincitore e perdite | `military.cpp` `end_battle` (battaglie regolari); `rebellion.cpp` (battaglie ribelli → evento politico rebel_battle). **Nessun registro dopo la fine** |
| Assedi e capitali | caduta di una capitale (`capital_falls`, solo del giorno, non salvato); occupazioni → eventi territoriali «occupation» | `war_city.cpp`, `military.cpp` |
| Economia | crisi (inizio, recupero), bancarotta e prestito forzato (solo testo) | `crises.cpp`, `economy.cpp` |
| Società, epidemie, disastri, eventi naturali | **non rappresentati** (nessun sistema) | — |
| Eventi di corte (Lua) | testo nel diario, senza struttura | `court_events.cpp` |

## 3. Persistente e temporaneo

- **Persistente e strutturato**: eventi politici, cronologia territoriale, rivendicazioni, trattati e archivio,
  violazioni, riconoscimenti, araldica, nomi, crisi.
- **Persistente ma solo testo**: diario (`log`), storia diplomatica (`diplomatic_history`).
- **Temporaneo**: guerre e battaglie (cancellate alla fine), `capital_falls` (del giorno), `WarStats` e telemetria
  (solo laboratorio).

## 4. Duplicazioni tra registri

| Fatto | Registri | Collegamento esistente |
|---|---|---|
| Fondazione, indipendenza, unificazione, restaurazione | evento politico + evento territoriale (le province trasferite) | `TerritorialEvent::political_event` |
| Cambio di capitale | evento politico «capital_moved» + evento territoriale «capital_moved» | `TerritorialEvent::political_event` |
| Riconoscimento del giudice ED-3.3 | evento politico «recognition» + `RecognitionRecord` | `RecognitionRecord::political_event` |
| Cessione per trattato | trattato di pace (clausole) + evento territoriale «cession» | `TerritorialEvent::treaty` |
| Alleanze, patti, embarghi | trattato ED-3.6 + `DiploRecord` testuale | nessuno (solo giorno e coppia) |
| Quasi tutto | registro strutturato + riga del diario | nessuno |

## 5. Eventi non registrati

- Dichiarazione e fine delle guerre: nessuna struttura, nessun id (`WarRecord` non ha id e sparisce alla pace).
- Battaglie regolari: dopo la fine resta solo il testo del diario.
- Ingresso degli alleati in una guerra: solo testo.
- Caduta di una capitale: non salvata.
- Bancarotta: solo testo.

## 6. Limiti dei registri precedenti e dati non recuperabili

- Eventi territoriali oltre i 20 000 e trattati, violazioni e riconoscimenti oltre i 5000: **persi**. Il numero
  perso è calcolabile dagli id (il primo id presente meno 1), il contenuto no.
- `province_history` tiene 96 cambi per provincia; la cronologia territoriale ED-3.5 ne è stata ricostruita alla
  migrazione 31→32 (fonte «migration»): per non duplicare, la nuova cronologia legge la cronologia territoriale e non
  `province_history`.
- Guerre e battaglie concluse prima di ED-3.7: **non recuperabili** come fatti strutturati (il diario ne conserva il
  testo, che non viene interpretato: estrarre fatti da frasi italiane sarebbe un'invenzione mascherata).
- `diplomatic_history`: testo libero; per il periodo coperto da ED-3.6 duplica i trattati; non viene importato.
- Lo scenario del 1444 non contiene storia precedente al 1444 (nessuna data di fondazione, nessuna guerra
  precedente): non viene generata.

## 7. Architettura proposta

1. **Modulo `src/sim/chronicle.{hpp,cpp}`**: `GameState::chronicle` (`ChronicleState`), registro append-only di
   `ChronicleEvent` senza limite, con id permanenti assegnati in ordine (data di gioco, poi sequenza), categoria,
   tipo, importanza 1–5, soggetto, altri Stati, province, guerra, trattato, dinastia, episodio, collegamenti,
   **fonte** (registro di dominio + id originale), **provenienza** (scenario, simulation, player, migration,
   derived, developer) e **attendibilità**, istantanea dei nomi al momento dell'evento.
2. **Pubblicazione centrale** `publish()` con chiave d'idempotenza «registro:id», chiamata dai punti di scrittura
   esistenti: `record_political_event`, chiusura riuscita di `TerritoryScope` e eventi fuori scope, `sign_treaty`,
   `end_treaty`, `record_violation`, `note_recognition`, `adopt()` araldico, `end_battle` (con soglia di rilevanza),
   crisi economiche. Gli eventi territoriali entrano solo quando l'operazione è conclusa, quindi un'operazione
   annullata non lascia tracce.
3. **Guerre**: la relazione «war» resta l'unica verità. Un sistema giornaliero «chronicle», installato per ultimo,
   confronta le coppie in guerra con quelle che la cronologia sa aperte: apertura → dichiarazione o ingresso in una
   guerra dello stesso giorno (stesso episodio); chiusura → fine, collegata al trattato di pace firmato quel giorno.
   La cronologia tiene solo l'id della guerra aperta, non duplica obiettivi o punteggi.
4. **Episodi e collegamenti**: evento territoriale con `political_event` → stesso episodio dell'evento politico;
   cessione con trattato → collegata al trattato; riconoscimento con evento politico → un solo evento, due fonti.
5. **Bootstrap 1444**: un evento «Situazione iniziale della campagna» con provenienza «scenario» (Stati, capitali,
   alleanze, guerre e governi dello scenario come riepilogo), **non** una fondazione per Stato.
6. **Migrazione 33→34**: la stessa importazione dai registri esistenti (provenienza «migration», idempotente per
   chiave), con le lacune dichiarate (registri limitati, guerre e battaglie precedenti non recuperabili).
7. **Indici derivati** (per Stato, provincia, guerra, trattato, dinastia, episodio, fonte), ricostruiti al
   caricamento e aggiornati a ogni pubblicazione; interrogazioni con filtri combinati, ricerca testuale e pagine.
8. **Ricostruzione territoriale a una data** dalla cronologia territoriale (proprietario e controllore registrati),
   con copertura dichiarata; vista storica della mappa che ridisegna i colori su una copia della campagna, senza
   toccare il mondo corrente.
9. **Interfaccia**: pannello «Cronologia» (mondo, filtri, ricerca, pagine, dettaglio, collegamenti, navigazione),
   sezione storica nel pannello dello Stato e in quello della provincia.
10. **Testi**: titoli dai dati strutturati e dai nomi dell'istantanea. I file `assets/localization/{it,en}.json`
    esistono ma **nessun codice li carica** (il simulatore e l'interfaccia scrivono in italiano): i modelli restano
    in italiano in un solo punto, pronti a passare alla localizzazione quando esisterà un caricatore.

## 8. Rischi di regressione

- **Determinismo**: la cronologia non usa numeri casuali, non entra nella somma di controllo e non viene letta da
  nessuna regola; da verificare confrontando le somme di controllo con il binario ED-3.6.
- **Prestazioni**: una pubblicazione per fatto e un confronto giornaliero delle guerre; da misurare.
- **Dimensione dei salvataggi**: registro senza limite; da misurare su campagne lunghe.
- **Rumore**: occupazioni e battaglie possono essere migliaia; importanza minore e soglie configurabili
  (`data/rules/chronicle.json`), filtrabili.
- **Ordine nello stesso giorno**: le guerre osservate a fine giornata hanno una sequenza successiva agli altri eventi
  del giorno; dichiarato.
