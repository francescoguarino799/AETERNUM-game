# ED-3.6 — Audit diplomatico

Data: 4 dicembre 2026. Brief: «AETERNUM — ED-3.6 — Diplomazia e riconoscimento internazionale».
Audit del codice reale prima di ogni modifica. Nessun file sorgente è stato toccato per scriverlo.

## 1. Architettura diplomatica esistente

La diplomazia non è un sistema da creare: esiste dal 27 ottobre 2026 (`docs/diplomacy.md`) ed è stata estesa da
fasi successive. È distribuita così:

| Area | Dove | Cosa c'è davvero |
|---|---|---|
| Opinione | `sim/diplomacy.{hpp,cpp}` `opinion()` | **direzionale** (A di B ≠ B di A), da −200 a +200. Somma: relazioni della campagna (alleanza +60, rivalità −60, guerra −100, …), religione e cultura delle corti, confine comune, fatti di partita (`GameState::opinion_events`, chiave «A>B», decadimento di 2 punti al mese). Ogni parte ha un'etichetta leggibile |
| Alleanze | `world::Relation` di tipo «alliance» in `campaign.relations` | proposta con consenso per opinione, rottura con perdita di opinione, massimo 3. **Nessuna data di fine, nessuna storia oltre a `DiploRecord`** |
| Guerra | `declare_war` (`military.cpp`) + `declare_war_on` (`diplomacy.cpp`) | la guerra è una relazione «war». Gli alleati del bersaglio entrano automaticamente in difesa (e la Corona in unione personale), se `can_declare_war` lo permette; i casi in cui un alleato **non può** entrare sono saltati in silenzio |
| Pace | `make_peace` (pace bianca), `war_peace.{hpp,cpp}` (E4.5/E4.5.1) | trattati di pace con **clausole strutturate** (`PeaceClause`: cessione, restituzione, liberazione, indipendenza, vassallaggio, unione, riparazioni, annessione, prigionieri, status quo), validazione, costo per clausola, offerte e controfferte (`PeaceOffer`), risposta dell'IA (`weigh_offer`), richieste dell'IA (`build_demands`). Le cessioni passano già da `transfer_provinces` (ED-3.5) |
| Tregue | `Truce{a,b,until}` | create da 4 percorsi (pace bianca, proposta accettata, `apply_treaty`, fondazione concordata); vietano la guerra |
| Trattati | `Treaty{id,type,a,b,since,until}` in `GameState::treaties` | tipi: `non_aggression`, `royal_marriage`, `embargo` (unilaterale), `trade_exemption`, `tariff_reduction` (`policy.cpp`, con effetto reale sui dazi). **Un trattato finito viene cancellato**: non resta traccia se non nel testo di `diplomatic_history` |
| Proposte | `Proposal{id,kind,from,to,day,expires}` | solo **dall'IA al giocatore** (alleanza, pace, patto, matrimonio). Tra Stati dell'IA si decide subito. Rifiuto: −10 di opinione |
| Storia | `DiploRecord{day,kind,a,b,text}` | testo per coppia, senza riferimento al trattato |
| Riconoscimento | ED-3.3: `StateIdentity::recognized_by / refused_by` + `recognizes()` / `set_recognition()` (`state_formation.cpp`) | **già bilaterale e direzionale**, ma solo per gli Stati dinamici: uno Stato dello scenario è riconosciuto da tutti, sempre, e non si può revocare. Giudizio mensile automatico dei soli Stati «in contatto» (Stato d'origine, i suoi alleati, i confinanti). Il giocatore **non viene mai interpellato** (`by == s.player` saltato). Ogni decisione è un `PoliticalEvent` «recognition» / «recognition_refused» |
| Divieti del mancato riconoscimento | `can_propose_alliance`, `basic_pair` (patto, matrimonio), `can_propose_trade_treaty` | alleanza, patto, matrimonio, accordo commerciale richiedono il riconoscimento reciproco. Pace, guerra, tregua no |
| Accesso militare | `MilitaryRules::access_relations` = alleanza, vassallo, unione personale (`military.json`) | simmetrico, derivato dalle relazioni; usato da `enterable_of` (movimento), `return_lands_of` (ritorno forzato), riparo e conquista, **e** da `can_declare_war` («c'è un legame»). Nessun accesso concesso per trattato |
| Dipendenze | relazioni «vassal», «tributary», «personal_union», «appanage», … dello scenario; `CrownUnion` (E4.5.1) | vassallaggio e unione imposti dalle clausole di pace; guerre d'indipendenza dell'IA |
| IA diplomatica | `think()` in `diplomacy.cpp`, ogni 3 mesi per Stato (turno da hash della sigla) | pace, alleanza (vicino o vicino del vicino con opinione reciproca ≥ 30), patto (con un vicino più forte), matrimonio, guerra per un pretendente, indipendenza, pretesa dinastica, guerra di conquista. Estrazioni sullo stream RNG del sistema. **Non rompe mai un'alleanza**, non conosce garanzie né accesso né continuità territoriale |
| IA commerciale | `policy.cpp` | regola di consenso agli accordi commerciali (`would_accept_trade_treaty`); da verificare se l'IA ne propone |
| Interfaccia | `game/diplomacy_card.{hpp,cpp}` (scheda «Diplomazia»), `trade_policy_card` («Commercio»), `state_history_card` (riconoscimento ED-3.3), `panel_ui.cpp` (azioni `ally:`, `pact:`, `accept:`, `stf:` …) | opinioni con le loro parti, alleati, tregue, patti, matrimoni, embarghi, proposte in attesa, cronologia della coppia |
| Salvataggi | `save.cpp`, formato 32 | trattati, proposte, tregue, storia diplomatica, opinioni di partita, identità (con il riconoscimento) già salvati |
| Telemetria | `decision_telemetry` | note sulle decisioni dell'IA (solo laboratorio) |

## 2. File e componenti interessati

- `src/sim/simulation.hpp` — `Treaty`, `Proposal`, `DiploRecord`, `Truce`, `StateIdentity`, `GameState`.
- `src/sim/diplomacy.{hpp,cpp}` — azioni, opinione, sistema mensile «diplomacy», IA «diplomatic_ai».
- `src/sim/military.cpp` — `can_declare_war`, `enterable_of`, `return_lands_of`.
- `src/sim/war_peace.{hpp,cpp}` — trattati di pace, `terms_cost`, `build_demands`, `weigh_offer`, tregua.
- `src/sim/state_formation.{hpp,cpp}` — riconoscimento, fondazione (tregua concordata), dissoluzione (cancella
  trattati, tregue, proposte, relazioni), restaurazione.
- `src/sim/policy.cpp` — accordi commerciali.
- `src/sim/succession.cpp`, `war_goals.cpp` — unioni, contese, obiettivi di guerra (usano rivendicazioni e `ceded_from`).
- `src/sim/territory.{hpp,cpp}` — ED-3.5: trasferimenti, rivendicazioni, continuità.
- `src/sim/save.{hpp,cpp}`, `src/sim/invariants.cpp`, `src/sim/engine.cpp`.
- `src/game/diplomacy_card.*`, `src/game/state_history_card.*`, `src/app/panel_ui.cpp`, `src/game/messages.cpp`.

## 3. Funzionalità effettivamente presenti

1. Opinione direzionale con motivi, limiti e decadimento.
2. Alleanze con consenso e rottura; difesa automatica degli alleati.
3. Patti di non aggressione con durata, rottura anticipata con costo, divieto di guerra mentre sono in vigore.
4. Matrimoni dinastici, embarghi, accordi commerciali con effetto sui dazi.
5. Pace strutturata a clausole con validazione e cessioni via `transfer_provinces`; tregue.
6. Riconoscimento bilaterale e direzionale per gli Stati dinamici, con divieti di alleanza, patto e commercio.
7. Proposte dell'IA al giocatore, con scadenza.
8. IA che conclude paci, alleanze, patti, matrimoni e dichiara guerre, deterministica (stream RNG per sistema).

## 4. Funzionalità mancanti

| # | Mancanza | Gravità |
|---|---|---|
| M1 | **Trattati senza ciclo di vita**: niente stato (attivo, scaduto, terminato, violato, annullato), niente clausole, causa, provenienza; il trattato finito viene cancellato | bloccante per la fase |
| M2 | **Alleanze fuori dal registro dei trattati**: nessuna data d'inizio per quelle di partita oltre al testo, nessuna fine registrata | importante |
| M3 | **Pace non registrata come trattato**: le clausole applicate non restano consultabili | importante |
| M4 | **Riconoscimento**: gli Stati dello scenario non possono essere disconosciuti; nessuna cronologia strutturata (solo eventi politici); il giocatore non viene interpellato; nessuna richiesta di riconoscimento | importante |
| M5 | **Fiducia** inesistente: un patto rotto pesa solo sull'opinione, che decade in pochi mesi | importante |
| M6 | **Violazioni** inesistenti: la guerra contro un firmatario di un patto è semplicemente vietata; abbandonare un alleato in guerra non è registrato; nessun obbligo non rispettato è annotato | bloccante per la fase |
| M7 | **Accesso militare per trattato** assente | importante |
| M8 | **Garanzie** assenti | importante |
| M9 | **Proposte solo verso il giocatore**: il giocatore non può chiedere accesso, garanzia, riconoscimento | importante |
| M10 | **Rivendicazioni**: nessuna regola di gioco crea rivendicazioni con scadenza (riserva ED-3.5); nessuna rinuncia per trattato | importante |
| M11 | **IA**: non usa continuità, exclavi ed enclavi (riserva ED-3.5); non rompe mai alleanze; nessun cooldown per coppia | importante |
| M12 | **Invarianti diplomatiche** assenti, salvo «relazione con uno Stato dissolto» | importante |
| M13 | **UI**: nessun elenco dei trattati per stato, nessuna violazione, nessuna fiducia | importante |

## 5. Duplicazioni individuate

- **Scadenza dei trattati commerciali due volte**: sia il sistema «diplomacy» sia `policy_month` li cancellano alla
  scadenza («either way once»). Va portata a un solo punto.
- **Tre punti cancellano trattati di uno Stato senza territorio o dissolto**: sistema mensile «diplomacy»,
  `dissolve_state`, rottura del matrimonio per guerra. Vanno portati a un'unica funzione di chiusura.
- **Quattro punti creano tregue** con regole uguali: vanno portati a un'unica funzione che registra anche il trattato.
- Nessun secondo sistema di pace o di partecipanti alla guerra va creato: `war_peace` e `declare_war_on` restano.

## 6. Compatibilità con ED-3.1–ED-3.5

- **ED-3.1** (regimi, dinastie): i tratti del sovrano agiscono già sulle soglie dell'IA (`TraitEffects`); restano.
- **ED-3.2** (ribellioni): i lati ribelli non sono Stati: nessun trattato con un movimento; la pace civile resta di
  ED-3.2.
- **ED-3.3** (Stati dinamici): il riconoscimento resta nelle liste di `StateIdentity` (nessun secondo registro); i
  divieti restano; la dissoluzione deve archiviare invece di cancellare.
- **ED-3.4** (araldica): nessuna interazione.
- **ED-3.5** (territorio): le clausole territoriali passano già da `transfer_provinces`; le rivendicazioni usano il
  registro; la continuità (`territory_shape`) serve all'IA.
- **Economia**: tasse delle province occupate al proprietario (decisione del brief, §12): nessun cambiamento.

## 7. Rischi di regressione

| Rischio | Contromisura |
|---|---|
| I lettori di `GameState::treaties` assumono che vi stiano solo trattati in vigore | il vettore resta «solo in vigore»; i finiti vanno in un archivio separato |
| Nuove decisioni dell'IA cambiano i checksum delle campagne | sistema nuovo con il proprio stream; i test confrontano esecuzioni uguali, non numeri fissati |
| Accesso per trattato in `access_relation` bloccherebbe le guerre («c'è un legame») | l'accesso per trattato entra solo nel movimento e nel ritorno forzato |
| Garante che entra in guerra in automatico | stesso meccanismo degli alleati difensivi, già esistente; l'IA può declinare se troppo debole, e allora è una violazione registrata |
| Opinione con la fiducia sposta le soglie dell'IA | peso contenuto e configurabile; misurato nelle campagne |
| Rivendicazioni da cessione rendono l'IA più revanscista | scadenza configurabile; misurata nelle campagne |
| Salvataggi 32 | migrazione esplicita 32→33 che ricostruisce dai dati presenti, senza inventare |

## 8. Strategia implementativa

1. **Registro dei trattati** (modulo nuovo `sim/treaties`): `Treaty` esteso con stato, date, clausole, causa,
   provenienza; archivio dei trattati finiti; un solo punto per firmare e uno per chiudere. Tutti i percorsi esistenti
   ci passano.
2. **Alleanze**: la relazione «alliance» resta la verità (come `owner` in ED-3.5); un trattato «alliance» in vigore la
   documenta, con un'invariante che le lega.
3. **Pace**: un trattato «peace» con le clausole applicate e la tregua come durata, creato dall'unica funzione che
   crea le tregue.
4. **Riconoscimento**: le liste ED-3.3 restano la verità; si estendono agli Stati dello scenario per la sola revoca
   esplicita; cronologia strutturata; richieste e proposte al giocatore.
5. **Fiducia** direzionale, parte dell'opinione.
6. **Violazioni** con conseguenze proporzionate; guerra con rottura dichiarata del patto.
7. **Nuovi tipi**: accesso militare (direzionale, verificato dal movimento) e garanzia (attivata dalla dichiarazione
   di guerra contro il garantito).
8. **Rivendicazioni**: regole di creazione (cessione per trattato, restaurazione, pretesa dinastica) e rinuncia per
   clausola di pace.
9. **IA**: sistema mensile nuovo per riconoscimento, garanzie, accesso, accordi commerciali, rotture e reazioni, con
   cooldown; continuità territoriale nelle richieste e nei costi di pace e nella scelta degli alleati.
10. **UI**: scheda «Diplomazia» estesa, scheda «Trattati», azioni nuove, notifiche.
11. **Salvataggi**: formato 33 con migrazione 32→33.
12. Invarianti, test, campagne lunghe, benchmark, screenshot, rapporto.
