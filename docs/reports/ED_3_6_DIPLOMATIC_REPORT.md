# ED-3.6 — Diplomazia e riconoscimento internazionale: rapporto

Data: 4 dicembre 2026. Brief: «AETERNUM — ED-3.6 — Diplomazia e riconoscimento internazionale».
Audit preliminare: [ED_3_6_DIPLOMATIC_AUDIT.md](ED_3_6_DIPLOMATIC_AUDIT.md). Stato: proposta come completata con
riserve (§11), in attesa di revisione. ED-3.7 non è iniziata.

## 1. Principio

La diplomazia esisteva già (opinione direzionale, alleanze, pace strutturata E4.5, tregue, patti, matrimoni, accordi
commerciali, riconoscimento ED-3.3). ED-3.6 non la sostituisce: le dà **memoria e regole**. Nessun secondo registro:

- l'alleanza resta una `world::Relation` di tipo «alliance»; il trattato «alliance» la documenta (data, causa,
  provenienza) e finisce quando la relazione finisce;
- ogni `Truce` ha un trattato «peace» con le clausole del trattato E4.5 che l'ha prodotta (`make_truce`); chiudere il
  trattato toglie la tregua con la stessa coppia e lo stesso termine;
- il riconoscimento resta nelle liste di `StateIdentity` (ED-3.3); il registro aggiunge solo la cronologia;
- le rivendicazioni restano nel registro ED-3.5; la sovranità passa sempre e solo da `transfer_provinces`.

Lo scenario del 1444 non riceve dati inventati: nessun riconoscimento negato, nessuna alleanza, garanzia o accesso
che lo scenario non contenga già. Le alleanze dello scenario ricevono un trattato con provenienza «scenario» e data
d'inizio sconosciuta (test `The1444StartInventsNoDisputeAndDocumentsTheScenario`).

## 2. Modulo `src/sim/treaties.{hpp,cpp}` (nuovo)

### 2.1 Registro e ciclo di vita

- `GameState::treaties` contiene **solo i trattati in vigore**; quelli finiti vanno in `DiplomacyState::archive`
  (massimo 5000, i più vecchi escono per primi) con `status` (`expired`, `terminated`, `violated`, `annulled`,
  `superseded`), `ended`, `end_reason`.
- Campi nuovi di `Treaty`: `status`, `proposed`, `ended`, `end_reason`, `cause`, `source` (scenario, partita),
  `clauses` (strutturate: tipo, parte, controparte, province, valore).
- API uniche: `sign_treaty`, `end_treaty`, `end_treaties_where`, `expire_treaties`, `treaty_in_force`,
  `make_truce`, `end_alliance`, `close_diplomacy_of` (Stato dissolto: tutto all'archivio, annullato).
- Sistema mensile **«treaties»**: scadenze, fine delle tregue, archivio; sistema **«treaty_ai»**: IA dei trattati.
  L'elenco canonico dei sistemi passa da 34 a 36.

### 2.2 Tipi di accordo

| Tipo | Direzione | Effetto reale |
|---|---|---|
| alleanza | simmetrica | come prima (relazione); rottura con alleato in guerra = violazione «mutual_defence» |
| patto di non aggressione | simmetrico | vieta la guerra; dichiararla = violazione esplicita, trattato «violated» |
| accesso militare | **direzionale** (A concede a B) | letto da `enterable_of` e `return_lands_of`; revoca mentre le truppe sono dentro = violazione |
| garanzia | A garantisce B | `honour_guarantees` chiamata da `declare_war_on`: il garante entra o viene registrato come inadempiente |
| accordi commerciali, embargo | come `policy.cpp` | ora firmati, chiusi e scaduti tramite il registro |
| pace | simmetrica | clausole del trattato E4.5, tregua collegata |
| matrimonio | simmetrico | la guerra lo termina (`terminated`) |

### 2.3 Violazioni, fiducia, attese

- `record_violation(trattato, clausola, autore, vittima)` → `DiplomacyState::violations`, messaggio, reazione
  dell'IA della vittima (può terminare altri trattati con l'autore).
- **Fiducia** direzionale «A>B», da −100 a +100: sale quando un alleato onora la difesa, crolla con una violazione o
  una rottura. Entra nell'opinione come parte «fiducia» (×500‰), leggibile nella scheda.
- **Periodi di attesa** «tipo:A>B» dopo un rifiuto, una proposta scaduta o una rottura (`broken_months`).
  `offer()` e `can_propose_alliance` li rispettano.

### 2.4 Riconoscimento

- Bilaterale e direzionale, ora anche verso gli Stati dello scenario: per loro si scrive solo `refused_by` (revoca
  esplicita), così nessun dato storico viene inventato.
- API: `can_request_recognition` / `request_recognition` (proposta al giocatore, con attesa al rifiuto),
  `can_grant_recognition` / `grant_recognition`, `can_withdraw_recognition` / `withdraw_recognition`.
- Ogni cambio passa da `set_recognition`, che registra la cronologia (`note_recognition`: riconosciuto, revocato,
  rifiutato) e annulla i trattati che richiedono il riconoscimento reciproco (`annul_for_recognition`).
- Il giudice ED-3.3 non salta più il giocatore: gli invia una proposta «recognition».

### 2.5 Rivendicazioni

Nuove origini nel registro ED-3.5, tutte con scadenza:

| Origine | Quando | Durata |
|---|---|---|
| treaty | provincia ceduta da una pace: la rivendica il vecchio proprietario | 25 anni |
| restoration | Stato restaurato: province perse dallo Stato originale (da `province_history`) | 25 anni |
| succession | `dissolve_union` (non per incorporazione) | 20 anni |

Nuova clausola di pace `renounce_claim` (validata, costo = un quarto della cessione, applicata con `end_claim`).
L'IA vincitrice la chiede. Nessuna rivendicazione nasce da etnia, cultura, religione o semplice confine.

### 2.6 Continuità nella pace

`terms_cost` moltiplica la cessione per `cession_weight` (exclave, isolamento, distanza dal nucleo, dalle regole
`diplomacy.json`); `build_demands` ordina le richieste per sviluppo × `demand_weight`. Le decisioni restano
deterministiche (stessa partita, stessa scelta).

### 2.7 IA diplomatica (`think_treaties`, sistema «treaty_ai»)

Turno per Stato da hash della sigla (ogni `ai_every_months`), estrazioni solo sullo stream RNG del sistema, quindi
deterministica a parità di seme (verificato: stessa somma di controllo su due esecuzioni). In ordine:

1. reazione: uno Stato leso di recente chiude ciò che ha ancora con il violatore;
2. alleanza che non regge più (opinione e fiducia sotto soglia, abbastanza vecchia, alleato in pace): rottura, una
   alla volta;
3. accesso militare: in guerra con uno Stato che non tocca, lo chiede a un vicino che lo tocca (al giocatore come
   proposta);
4. in pace: garanzia a un vicino debole minacciato da uno Stato più forte che lo detesta;
5. in pace: esenzione commerciale con un vicino gradito, se entrambi la accettano secondo `policy.cpp`.

La risposta alle richieste di riconoscimento è in `answer_proposal` (`recognition_accept_opinion`, default 0).
Nell'IA delle alleanze (`think()`) si aggiunge il bonus `guards_exclave` (un alleato che protegge un'exclave) e il
salto delle coppie in attesa.

### 2.8 Invarianti (`check_diplomacy`, chiamato da `check_invariants`)

Identificativi validi e unici; termine dopo l'entrata in vigore; nessuna clausola che lega uno Stato a se stesso;
nessuna provincia ceduta due volte; embargo e accordo commerciale non insieme; in vigore = stato «active», non
scaduto, non prima della firma o della proposta; parti esistenti e non dissolte; riconoscimento reciproco per i
tipi che lo richiedono; nessun doppio trattato dello stesso tipo per coppia (pace esclusa); archivio sempre con
fine; alleanza ⇔ trattato «alliance»; pace ⇔ tregua; cessione con trasferimento registrato; violazione con trattato
e clausola esistenti; nessuno Stato riconosciuto e non riconosciuto dallo stesso giudice, nessuno che giudica se
stesso; Stato dinamico non dissolto presente nel registro; cronologia del riconoscimento con autore e destinatario
validi; nessuna proposta doppia, nessuna proposta durante l'attesa.

## 3. Modifiche motivate in `src/sim/` fuori dal nuovo modulo

| File | Modifica | Motivo |
|---|---|---|
| `diplomacy.cpp/.hpp` | alleanza, rottura, patti, matrimonio, embargo, proposte, IA tramite il registro; violazioni, fiducia, attese; nuovi tipi di proposta | è il sistema diplomatico |
| `policy.cpp` | accordi commerciali tramite il registro | stessi trattati, un solo registro |
| `state_formation.cpp` | riconoscimento anche per gli Stati dello scenario, cronologia, fondazione con `make_truce`, dissoluzione con `close_diplomacy_of`, rivendicazioni di restaurazione, proposta al giocatore | riconoscimento e Stati dinamici sono nel brief |
| `war_peace.cpp` | `renounce_claim`, rivendicazione per cessione, pesi di continuità, `make_truce` | regole delle rivendicazioni e della pace |
| `succession.cpp/.hpp` | `dissolve_union(..., leaves_claim)` | rivendicazione di successione |
| `territory.cpp` | nomi delle tre nuove origini | lettura in interfaccia |
| `military.cpp` | accesso per trattato in `enterable_of` / `return_lands_of` | l'accesso deve avere effetto; nessun'altra regola militare toccata |
| `engine.cpp` | installazione dei due sistemi, geografia nello stato | composizione |
| `invariants.cpp` | chiamata a `check_diplomacy` | invarianti |
| `save.cpp/.hpp` | formato 33 | salvataggi |
| `simulation.hpp`, `war_state.hpp` | campi e commenti | modello dati |

Nessuna modifica all'economia. Regola economica (§12 del brief): **le tasse di una provincia occupata restano al
proprietario**; è la regola attuale, documentata e non cambiata.

## 4. Interfaccia

- Scheda «Diplomazia» (`diplomacy_card.cpp`): opinioni con «Fiducia in noi», «Nostra fiducia», «Rivale»; sezione
  «Riconoscimento» (ci riconosce / lo riconosciamo, con azioni); legami con accesso e garanzie; nuove azioni
  (`access_ask`, `access_give`/`access_revoke`, `guarantee`/`unguarantee`, `guarantee_ask`,
  `recognize`/`unrecognize`, `recognize_ask`, `breakwar`); proposte dei nuovi tipi con Accetta/Rifiuta.
- Nuova scheda **«Trattati»**: In vigore (con clausole e provenienza), Archivio (stato, fine, motivo), Violazioni,
  Cronologia del riconoscimento.
- Pannello provincia: le rivendicazioni mostrano le nuove origini e la scadenza.
- Messaggi: le notizie diplomatiche (violazioni, scadenze, accesso, garanzie, riconoscimento, accordi commerciali,
  embarghi) sono nella categoria «Diplomazia».
- Comando di script `diplomacy` nell'editor (`editor_mode.cpp`) per gli screenshot e lo smoke test.

## 5. Salvataggi

Formato **33**. Chiave «diplomacy» (archivio, violazioni, fiducia, attese, cronologia del riconoscimento, contatori);
trattati con tutti i campi nuovi; identità scritte anche quando hanno solo `refused_by`. Migrazione 32→33: le
alleanze e le tregue esistenti ricevono il loro trattato al caricamento (provenienza «migrazione», clausole delle
vecchie paci sconosciute), i riconoscimenti ED-3.3 la loro cronologia dagli eventi politici; nessuna relazione,
tregua o riconoscimento aggiunto o tolto. Test
`Format33KeepsTheRecordsAndFormat32IsMigrated`. I salvataggi dell'utente non sono stati toccati: tutte le prove usano
cartelle temporanee (`--saves`).

## 6. Test

### 6.1 Suite complete

| Suite | Superati | Falliti | Saltati |
|---|---|---|---|
| CI (clang, `-Werror`), binario prima dell'ultima correzione di visualizzazione | 1652 | 0 | 7 |
| CI dopo la correzione, filtro `*Diplomacy*:*Card*:*Hud*:*Message*` | 69 | 0 | 0 |
| Release, completa (con la correzione) | 1652 | 0 | 7 |

I 7 saltati sono i 6 benchmark (attivati solo da variabile d'ambiente) e `Grib.ReadsARealEra5FileWhenOneIsGiven`
(nessun file ERA5). Prima esecuzione completa in CI: 2 fallimenti, corretti (conteggio dei sistemi 34→36; trattato
dello scenario con `proposed = 0` scambiato per una proposta successiva alla firma, perché i giorni del 1444 sono
negativi).

### 6.2 Test diplomatici (`tests/test_diplomacy_ed36.cpp`, 13 test, tutti superati)

Corrispondenza con i casi 17.1–17.10 del brief:

| Caso | Test |
|---|---|
| 17.1 scenario non inventato | `The1444StartInventsNoDisputeAndDocumentsTheScenario` |
| 17.2 riconoscimento | `RecognitionIsDirectionalRecordedAndWithdrawable`, `ARecognitionRequestToThePlayerIsAProposalWithACooldown` |
| 17.3 ciclo di vita | `TreatiesHaveALifeAndEndInTheArchive` |
| 17.4 alleanze e violazioni | `BreakingAnAllianceWhileTheAllyIsAtWarIsAViolation` |
| 17.5 accesso militare | `MilitaryAccessIsDirectionalAndReadByTheMovement` |
| 17.6 garanzie e patti | `AGuaranteeIsHonouredOrViolated`, `AWarAgainstAPactIsAnExplicitViolation` |
| 17.7 pace e rivendicazioni | `APeaceRecordsItsClausesAndCessionsLeaveExpiringClaims` |
| 17.8 continuità | `ContinuityWeighsTheCostOfACession` |
| 17.9 Stati dissolti | `ADissolvedStateLeavesItsTreatiesToTheArchiveNotToItsSuccessor` |
| 17.10 salvataggi e determinismo | `Format33KeepsTheRecordsAndFormat32IsMigrated`, `TwoYearsOfCampaignAreDeterministicAndStable` |

### 6.3 Campagne, crisi, stress (`tests/bench_diplomacy.cpp`)

Eseguito da solo, binario Release, `AETERNUM_ED36_BENCH=docs/reports/phase-ed-3.6/bench_ed36.json` (dati grezzi
lì), 10 anni per seme, invarianti controllate ogni anno.

| Seme | ms/anno | Alleanze in vigore | Garanzie | Accessi | Patti | Archivio | Violazioni | Guerre aperte | Rivendicazioni «treaty» attive |
|---|---|---|---|---|---|---|---|---|---|
| 1444 | 3315 | 27 | 9 | 0 | 18 | 43 | 0 | 1 | 30 |
| 1444 (ripetizione) | 3087 | 27 | 9 | 0 | 18 | 43 | 0 | 1 | 30 |
| 7 | 3265 | 24 | 5 | 0 | 14 | 54 | 0 | 2 | 30 |
| 2026 | 2990 | 28 | 7 | 4 | 24 | 62 | 0 | 7 | 21 |

- **Determinismo**: seme 1444 eseguito due volte, stessa somma di controllo (`10045216349414284357`).
- **Stabilità**: nessuna coppia ha fatto due volte la stessa alleanza (`alliance_pairs_made_twice = 0`), nessuna
  alleanza rotta in 10 anni, nessuna proposta pendente a fine campagna, invarianti 0 ogni anno.
- Le 2 alleanze dello scenario (le uniche che contiene) restano in vigore con provenienza «scenario».
- **Nessuna violazione è nata spontaneamente** in 30 anni di campagna complessivi: le violazioni sono provate solo
  dai test e dagli scenari forzati. Ne segue che le soglie dell'IA sono prudenti; vedi §11.
- Nessuna cronologia di riconoscimento nelle campagne normali: nessuno Stato dinamico è nato in 10 anni con questi semi.

**Crisi** (secessioni in 11 Stati, metà concordate e metà per guerra, poi 2 anni): 28 Stati fondati,
riconoscimenti 101 concessi, 15 rifiutati, 4 richieste al giocatore; 38 paci e 38 tregue in vigore, 9 guerre aperte;
violazioni 0, invarianti 0; 7982 ms per i 2 anni.

**Stress**: archivio portato al limite di 5000 voci con 5000 violazioni registrate; `check_diplomacy` completo
6,3 ms, 0 righe; `check_invariants` completo con tutti i registri pieni 11,0 ms, 0 violazioni.

## 7. Prestazioni

### 7.1 Costi diplomatici (binario Release, `bench_ed36.json`)

| Misura | Valore |
|---|---|
| firma + fine di un trattato | 0,43 µs |
| opinione di una coppia (con fiducia) | 6,9 µs |
| `cession_weight` di una cessione | 189 µs |
| `guards_exclave` per coppia | 199 µs |
| `check_diplomacy` con archivio e violazioni pieni | 6,3 ms |
| `check_invariants` completo con tutti i registri pieni | 11,0 ms |
| campagna di 10 anni | 2990–3315 ms/anno (4 esecuzioni) |

### 7.2 Confronto con ED-3.5

Stesso benchmark di ED-3.5 (`TerritoryBench.CostsAndCampaigns`, 10 anni, due giri), eseguito in sequenza sullo
stesso PC: prima il binario ED-3.5 conservato, poi quello ED-3.6. Una sola esecuzione per binario: le differenze
piccole sono dentro il rumore (i due giri dello stesso binario differiscono già del 5–8%). Dati grezzi:
`docs/reports/phase-ed-3.6/bench_ed35_on_ed36.json`; riferimento ED-3.5: `docs/reports/phase-ed-3.5/bench_ed35.json`.

| Misura | ED-3.5 | ED-3.6 | Differenza |
|---|---|---|---|
| campagna, giro 1 | 29 567 ms | 31 102 ms | +5,2% |
| campagna, giro 2 | 28 177 ms | 33 517 ms | +19,0% |
| media dei due giri | 28 872 ms | 32 310 ms | **+11,9%** |
| aggiornamento dei confini (`border_update`) | 1391 µs | 1949 µs | +40% |
| forma di uno Stato | 178 µs | 195 µs | +10% |
| cessione | 3,2 µs | 1,9 µs | −41% |
| trasferimento di 20 province | 17,7 µs | 17,4 µs | pari |
| invarianti con cronologia piena | 10,8 ms | 9,3 ms | −14% |
| anno con Stati dinamici | 4068 ms | 3413 ms | −16% |
| rivendicazioni a fine campagna | 314 | 344 | +30 (le nuove origini «treaty») |

Il costo in più della campagna (circa 0,3 s/anno) viene dai due sistemi nuovi («treaties», «treaty_ai») e dalle
invarianti diplomatiche. L'aumento di `border_update` non tocca codice modificato in ED-3.6 (la funzione è di
ED-3.5): con una sola esecuzione non posso dire se è rumore o un effetto indiretto; è segnato fra le riserve.

## 8. Screenshot

Gioco reale (binario Release), cartella di salvataggio temporanea, comandi di script `diplomacy` e `shot`
(`artifacts/phase-ed-3.6/sessione_diplomazia.txt`, log in `.log`). **FORZATO** = situazione provocata da script,
non nata dalla partita. Tutte le immagini sono catture del gioco, nessun mockup.

| # | File | Contenuto | Origine |
|---|---|---|---|
| 01 | `01_diplomazia_venezia_1444.png` | scheda Diplomazia di Venezia nel 1444 | naturale |
| 02 | `02_diplomazia_milano_vista_dal_giocatore.png` | Milano vista dal giocatore | naturale |
| 03 | `03_azioni_diplomatiche_milano.png` | opinioni, fiducia, riconoscimento, azioni | naturale |
| 04 | `04_trattati_austria_alleanza_dello_scenario.png` | scheda Trattati: alleanza Austria–Zurigo dello scenario | naturale |
| 05 | `05_alleato_in_guerra_FORZATO.png` | Portogallo alleato della Castiglia, in guerra con l'Aragona | FORZATO |
| 06 | `06_alleanza_violata_FORZATO.png` | alleanza rotta: archivio e violazione | FORZATO |
| 07 | `07_accesso_militare_ottenuto_FORZATO.png` | Castiglia ottiene l'accesso dalla Francia | FORZATO |
| 08 | `08_accesso_revocato_violazione_FORZATO.png` | accesso revocato: violazione | FORZATO |
| 09 | `09_garanzia_ricevuta_FORZATO.png` | Savoia garantita dalla Francia | FORZATO |
| 10 | `10_riconoscimento_revocato_da_milano_FORZATO.png` | Milano non riconosce più Venezia | FORZATO |
| 11 | `11_richiesta_di_riconoscimento_al_giocatore_FORZATO.png` | proposta di riconoscimento al giocatore | FORZATO |
| 12 | `12_cronologia_del_riconoscimento_FORZATO.png` | cronologia del riconoscimento | FORZATO |
| 13 | `13_trattato_di_pace_con_clausole_FORZATO.png` | pace con clausola di cessione di Faro | FORZATO |
| 14 | `14_rivendicazione_per_cessione_FORZATO.png` | Faro: rivendicazione portoghese «cessione per trattato», scade 1469-01-03 | FORZATO |
| 15 | `15_guerra_contro_il_patto_violazione_FORZATO.png` | guerra contro un patto: violazione (si vede anche la pace automatica Castiglia–Aragona) | FORZATO |
| 16 | `16_smoke_trattati_venezia_dopo_un_anno.png` | smoke test: Trattati di Venezia dopo un anno | scriptato |

Due difetti di visualizzazione trovati guardando le catture (righe vuote con «non documentato», provenienza
«scenario» ripetuta) sono stati corretti e le catture rifatte.

### Smoke test

**Scriptato, non manuale** (`artifacts/phase-ed-3.6/smoke_diplomazia.txt`): Venezia come giocatore; azioni dal
percorso dei pulsanti della scheda (`run_card_action`): patto con Milano, accesso a Milano, garanzia a Ferrara,
revoca e ripristino del riconoscimento della Savoia, revoca dell'accesso → violazione. Nel corso dell'anno Milano ha
reagito terminando il patto. 365 giorni di gioco, salvataggio, caricamento, registri identici, invarianti 0. Nessuna
sessione giocata a mano.

## 9. Compatibilità

- Salvataggi 32 caricati e migrati; salvataggi 33 non leggibili da versioni precedenti.
- Nessuna dipendenza nuova, nessun framework grafico nuovo.
- Nessun processo del gioco lasciato aperto.

## 10. Regole non cambiate

Logica militare ed economica invariata fuori dall'accesso per trattato; tasse delle province occupate al
proprietario; ED-3.5 non riaperta (solo nuove origini nel suo registro e chiamate a `transfer_provinces`).

## 11. Riserve e rischi noti

1. **Stati senza territorio**: perdono ora le alleanze, anche quelle dello scenario (prima restavano). È coerente con
   le invarianti, ma cambia il comportamento di alcuni Stati esiliati.
2. **Messaggi**: embarghi e accordi commerciali sono passati nella categoria «Diplomazia»; chi filtrava «Commercio»
   non li vede più lì.
3. **Rivendicazioni revansciste**: cessioni e restaurazioni producono rivendicazioni di 25 anni che l'IA può usare
   per nuove guerre; la clausola `renounce_claim` le limita, ma il bilanciamento è da osservare su partite lunghe.
4. **Costo di `guards_exclave`**: calcolo per coppia nell'IA delle alleanze (misurato in §7).
5. Viste a schermo con scenari forzati; nessuna partita giocata a mano.
6. L'IA dei trattati è deterministica ma semplice: non negozia contropartite.
7. **Nessuna violazione spontanea** nelle campagne di 10 anni (3 semi) né nella crisi: l'IA rompe le alleanze solo
   con opinione e fiducia molto basse, e nelle campagne nessuna sua guerra ha colpito un patto in vigore. Il meccanismo è provato dai test, ma la
   sua frequenza in partita è da calibrare (soglie in `diplomacy.json`).
8. Nessuna alleanza è finita in 10 anni: le alleanze sono ora molto stabili; da osservare su orizzonti più lunghi.
9. Prestazioni: campagna +11,9% rispetto a ED-3.5 e `border_update` +40%, misurati una sola volta (§7.2).
