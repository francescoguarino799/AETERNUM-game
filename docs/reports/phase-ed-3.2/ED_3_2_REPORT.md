# ED-3.2 — Ribellioni, rivolte e guerre civili

Macrofase «Evoluzione dinamica del mondo e degli Stati». Fase precedente: ED-3.1 (Fase 3.1, «Sistema politico e
identità degli Stati», completata con riserve, [PHASE_3_1_REPORT.md](../phase-3.1/PHASE_3_1_REPORT.md)).

Esito proposto: **completata con riserve** (sezione 14). In attesa della revisione del proprietario. ED-3.3 non è iniziata.

## 1. Audit iniziale

Verificato nel codice prima di scrivere il sistema, non dedotto dai nomi.

| Sistema | Stato attuale (prima di ED-3.2) | Intervento |
|---|---|---|
| Instabilità politica | `Country::stability` (millesimi di punto, economia), `Polity::legitimacy`, `crisis.level` 0–3, `centralization`, `army_loyalty` (politica). Funzionanti, salvati. | Riusati come cause; nessuna seconda stabilità. |
| Malcontento provinciale | Assente. Esisteva solo un malcontento per **fazione** (`Faction::support_*`), non per provincia. | Nuovo: `GameState::discontent` (provincia → `Discontent`). |
| Movimenti ribelli | Assenti come entità. `Polity::revolution` è una crisi di palazzo astratta (fazioni, nessun territorio, nessun esercito). | Nuovo: `RebelMovement`. La rivoluzione astratta resta (vedi §13). |
| Eserciti ribelli | Assenti. Il sistema militare conosce solo Stati come proprietari. | Nessun sistema parallelo: la «fazione» `~R<id>` è un proprietario di eserciti in `sim/military`. |
| Controllo territoriale | `ProvinceState::owner` / `controller`, assedi e liberazioni (`occupy`), registro `province_history`. Funzionante. | Il controllore può essere una fazione; il proprietario non cambia mai. |
| Guerre civili | Solo `SuccessionContest::civil_war` (contesa per il trono) e `revolution.civil_war` (flag astratto). Nessuna struttura con fazioni, forze, perdite. | Nuovo: `CivilWar`. La contesa dinastica genera un movimento dinastico che la combatte sulla mappa. |
| Repressione | Assente come azione del governo su un territorio (esistevano decisioni politiche sulle fazioni). | Nuove azioni `rebel_action`. |
| Governo rivale | Assente. | `CivilWar::rival_government` (governo provvisorio, corte del pretendente, giunta). |
| Fine delle rivolte | La rivoluzione astratta finisce per esito delle fazioni; le contese per il trono in `sim/succession`. | Esiti verificabili: governo, ribelli, compromesso, stallo. |

Dati assenti nello scenario e quindi **non usati**: religione e cultura per provincia (i campi esistono, vuoti),
popolazione, carestie. In `data/rules/rebellion.json` sono elencate con `available: false` e il codice non le legge mai.

## 2. Architettura precedente

- Mese: economia → politica (fazioni, crisi, rivoluzioni astratte) → statehood (3.1) → diplomazia → IA.
- Giorno: militare (marce, battaglie, assedi), IA militare.
- Eventi politici: `PoliticalEvent` della fase 3.1, salvati nel formato 28.
- Guerra: `at_war(s, a, b)` legge le relazioni della campagna e i registri di guerra; `holder_of` = controllore o proprietario.

## 3. Architettura introdotta

File nuovi:

- `src/sim/rebels.hpp` — ciò che serve a `sim/military`: `is_rebel_side`, `movement_of_side`, `rebel_war`,
  `facing_revolt`, `rebel_side_name`, gli agganci `note_rebel_battle` / `note_rebel_control`.
- `src/sim/rebellion.hpp/.cpp` — regole, malcontento, movimenti, insurrezioni, guerre civili, azioni, IA, ordini.
- `data/rules/rebellion.json` — tutti i parametri, commentati.
- `src/game/rebellion_card.hpp/.cpp` — scheda «Rivolte» e aree per la mappa.
- `tests/test_rebellion.cpp` (30 test), `tests/bench_rebellion.cpp` (benchmark, fuori dalla suite normale).

Sistemi installati (`install_rebellion`, dopo `install_statehood`):

- `rebellion`, mensile (ogni `update_months`): `update_discontent` → `update_movements` → `government_ai` →
  reclutamento del governo → `rebel_orders`.
- `rebel_orders`, giornaliero, ogni 5 giorni: ordini agli eserciti delle rivolte e a quelli degli Stati IA contro di esse.

Lista canonica dei sistemi (`engine.cpp`): 31 voci (`rebel_orders` dopo `ai_march_pace`, `rebellion` dopo `politics`).

### La fazione `~R<id>`

Un movimento in armi è una «fazione» con etichetta `~R<id>`, mai uno Stato:

- i suoi eserciti sono `Army` con `owner = "~R<id>"`: marciano, combattono, assediano e subiscono perdite con il codice di
  `sim/military`, senza duplicazioni;
- `at_war(fazione, Stato)` è vero solo con lo Stato in cui è nata e solo finché è in armi; con qualunque altro Stato è falso;
- una provincia presa ha `controller = "~R<id>"`; `owner` resta lo Stato;
- `invariants.cpp` accetta la fazione come proprietario di eserciti e come assediante solo se il movimento esiste ed è in armi.

### Modifiche a `src/sim/` (motivate)

| File | Modifica | Motivo |
|---|---|---|
| `simulation.hpp` | `Discontent`, `RebelMovement`, `CivilWar`, contatori; `PoliticalEvent` + `movement`, `conflict`, `province` | entità della fase; eventi del 3.1 riusati, non duplicati |
| `simulation.cpp` | checksum: malcontento, movimenti, guerre civili (vuoti = checksum invariato) | determinismo verificabile |
| `save.cpp/.hpp` | formato 29, blocco `rebellion`, migrazione 28→29 banale | i salvataggi conservano rivolte e guerre civili |
| `military.cpp` | `at_war` e `enterable_of` conoscono le fazioni; nome della fazione; agganci su battaglia e controllo | eserciti ribelli nel sistema esistente |
| `invariants.cpp` | eserciti e assedi di una fazione in armi; controlli su malcontento, movimenti, guerre civili | salvataggi incoerenti rifiutati |
| `engine.cpp/.hpp` | carica `rebellion.json`, installa il sistema | integrazione |
| `ai.cpp` | uno Stato con una rivolta in armi non scioglie eserciti | l'IA non resta disarmata davanti a una rivolta |
| `diplomacy.cpp` | una guerra civile del nuovo sistema conta come debolezza interna (come quella dinastica) | coerenza della valutazione diplomatica |

Nessun valore economico o militare esistente è stato cambiato.

## 4. Modello di malcontento

Ogni provincia con proprietario ha un valore 0–1000 (millesimi). Ogni mese:

1. Si calcola un **obiettivo** come somma di termini, ciascuno da un valore della simulazione:

| Causa | Fonte | Valore (millesimi) | Tipo di movimento |
|---|---|---|---|
| stabilità | `Country::stability < 0` | 100 per punto, max 300 | popolare |
| legittimità | `Polity::legitimacy < 500` | fino a 250 | politico |
| crisi | `crisis.level` | 70 per livello | politico |
| imposte | `tax_level` | alte +120, basse −60 | popolare |
| occupazione straniera | controllore ≠ proprietario (non ribelle) | 150 | popolare |
| devastazione | `CityState::level` | 50 per livello, max 200 | popolare |
| scarsità | `ProvinceEconomy::supply_permille` | (1000 − x)/3, max 200 | popolare |
| sconfitte in guerra | perdite maggiori in una guerra in corso | 80 | popolare, militare |
| successione contestata | `SuccessionContest` | 150, in guerra civile 250 | dinastico |
| cambio di regime | evento `regime` negli ultimi 24 mesi | 120 | politico |
| provincia ceduta | `ceded_from` ≠ proprietario | 250 (×0,3 se autonoma) | indipendentista |
| potere locale | `local_authority` non vuoto | 120 (×0,3 se autonoma) | aristocratico |
| accentramento | `centralization > 500` | fino a 150 (×0,3 se autonoma) | aristocratico |
| bancarotta | credito chiuso | 100 | popolare, militare |
| esercito infedele | `army_loyalty < 400`, dove c'è un esercito dello Stato o nella capitale | fino a 200 | militare |
| rivolta vicina | provincia confinante, stesso proprietario, in rivolta armata | 80 | — |
| repressione | risentimento lasciato dalle azioni | quanto resta | — |
| concessioni | sollievo lasciato dalle azioni | negativo | — |

2. La parte positiva è moltiplicata per il fattore del regime (`regime_factor`: monarchia 1,0, repubblica 0,9, governo
   militare 1,1, provvisorio 1,2, repubblica rivoluzionaria 1,1).
3. Il valore si muove verso l'obiettivo: sale al massimo di 40 al mese (20 dove c'è un esercito dello Stato), scende di 30.
4. Risentimento e sollievo svaniscono di 15 e 10 al mese. Le voci a zero sono cancellate (nessuna memoria inutile).

Ogni provincia conserva le sue cause con il peso, in ordine. Un evento singolo non basta: servono mesi di condizioni
cattive in province **collegate**.

## 5. Movimenti

Fasi: **malcontento** (solo valore) → **opposizione organizzata** → **movimento ribelle** → **insurrezione armata** →
**guerra civile** → concluso.

- **Nascita**: province collegate (grafo terrestre) dello stesso Stato con malcontento ≥ 420, almeno 2, dello stesso
  tipo dominante (il tipo su cui pesano di più le cause), dove non c'è già un movimento di quel tipo. Al massimo 3
  movimenti attivi per Stato. Il movimento dinastico nasce solo da una contesa per il trono diventata guerra civile.
- **Diffusione**: ogni mese fino a 2 province confinanti con malcontento ≥ 330 e una causa del suo tipo; un esercito
  dello Stato nella provincia lo tiene fuori. Nessuna propagazione automatica a tutto lo Stato.
- **Perdita di sostegno**: lascia le province sotto 280 (non quelle che tiene con le armi); si scioglie con sostegno
  sotto 300 per 6 mesi o senza province.
- **Organizzazione**: (sostegno − 420)/4 al mese, tra −40 e +60; −20 per ogni provincia con un esercito dello Stato
  (max −80); +10 con un capo vivo. Movimento da 300; insurrezione con organizzazione ≥ 600, sostegno ≥ 500 e 3 mesi come
  movimento.
- **Unione**: due movimenti dello stesso tipo e Stato che si toccano diventano uno (il più grande o quello armato
  assorbe l'altro; eserciti e province passano alla fazione che resta).
- **Frammentazione**: un movimento non armato e poco organizzato (< 400) le cui province si separano in due gruppi
  di almeno 2 si divide; il nuovo ha metà dell'organizzazione.
- **Capi**: solo personaggi esistenti (capo della fazione politica adatta, o il pretendente). Nessuno inventato.

Tipi: popolare, indipendentista, dinastico, aristocratico, politico, militare. Il tipo **religioso** esiste nelle regole
ma non può nascere: lo scenario non ha la religione delle province. Il politico prende un orientamento solo tra le
ideologie repubblicane disponibili all'anno corrente (`statehood.json`): nel 1444 nessuna ideologia anacronistica.

## 6. Sistema militare dei ribelli

- **Insurrezione**: primi reggimenti (metà della capacità, almeno 1) in una provincia del movimento senza eserciti
  dello Stato. Unità: fanteria (`rebellion.json`).
- **Capacità**: sviluppo delle province × 100 uomini × sostegno × organizzazione; le province tenute contano 1,5 volte;
  massimo 30 reggimenti. Un reggimento ogni 2 mesi finché c'è capacità. Nessuna tesoreria: gli uomini vengono dalle
  province, mai senza limite.
- **Ordini** (ogni 5 giorni): attaccare un esercito dello Stato vicino che possono battere (forza ≤ 0,8 della loro);
  altrimenti la capitale in guerra civile se hanno il doppio della guarnigione; altrimenti le province del movimento
  ancora tenute dallo Stato. In stallo restano fermi.
- **Sconfitta**: senza uomini e senza province per un mese → vittoria del governo, eserciti sciolti.

## 7. Controllo territoriale

- Proprietario, controllore e presenza militare restano distinti; la fazione è solo controllore.
- Conseguenze del controllo ribelle: la provincia è base di reclutamento (conta 1,5 nella capacità) e di raccolta; conta
  per il passaggio a guerra civile (3 province) e per la vittoria (metà delle province o la capitale); i vicini dello
  stesso Stato ricevono la causa «rivolta nelle province vicine».
- Per lo Stato valgono le regole già esistenti per una provincia non controllata dal proprietario, verificate nel codice:
  niente reclutamento (`can_recruit`: «la provincia è occupata»), niente rinforzi (`reinforceable`), niente investimenti
  (`can_invest`), produzione di merci ridotta (`goods.json`, `occupied_production`). **Le imposte invece no**: il conto
  mensile (`forecast`) tassa le province per proprietario, anche quando un nemico straniero le occupa. Non è stato
  cambiato: il brief vieta di toccare i valori economici esistenti per il nuovo sistema. Riserva in §14.
- A fine conflitto le province tornano al proprietario (`return_provinces`), registrate in `province_history`.

## 8. Guerre civili

Un'insurrezione diventa guerra civile quando i ribelli hanno il 40 % degli uomini dello Stato, o 3 province, o la
capitale. Un secondo movimento in armi nello stesso Stato si unisce alla guerra in corso (coalizione).

`CivilWar`: id, Stato, inizio, causa, governo in carica (id del governo 3.1), movimenti (fazioni), obiettivi, governo
rivale e suo capo, perdite delle due parti (dalle battaglie), stato (in corso, stallo, conclusa), esito.

Esiti:

- **Vittoria del governo**: eserciti sciolti, province restituite, malcontento −100 ma risentimento +100, stabilità +0,2,
  legittimità +3 %. Un movimento dinastico sconfitto azzera il sostegno del pretendente.
- **Vittoria dei ribelli** (capitale, metà delle province, o forze doppie per 3 mesi): obiettivi attuati —
  popolare: imposte al minimo e nuovo governo; indipendentista e aristocratica: autonomia delle province (più
  accentramento −300 per l'aristocratica); dinastica: il pretendente sul trono; politica e militare: cambio di regime
  con le transizioni della politica. Legittimità −15 %. Gli eserciti passano allo Stato (se i ribelli prendono il potere)
  o si sciolgono. **Nessun nuovo Stato.**
- **Compromesso** (trattativa accettata): concessioni, amnistia, eserciti sciolti; il movimento torna movimento in
  tregua (non riprende le armi per 12 mesi).
- **Stallo**: nessuna battaglia né provincia cambiata per 6 mesi con forze tra 0,6 e 1,6 volte; i ribelli si fermano,
  la trattativa diventa accettabile.

## 9. Azioni del governo

Ogni azione dichiara costo, requisiti, conseguenze e, se non possibile, il motivo. Una sola azione ogni 6 mesi per
movimento. Le probabilità usano solo il flusso casuale della simulazione (`rebellion:<azione>:<id>`).

| Azione | Requisiti | Effetto |
|---|---|---|
| Reprimere | esercito dello Stato nelle sue province; non in armi | probabilità 0,5 + (rapporto di forze − 1) × 0,3, tra 0,1 e 0,9; riuscita: organizzazione −35 %, malcontento −120, risentimento +150; fallita: organizzazione +5 %, risentimento +200, legittimità di nuovo −3 %; sempre stabilità −0,3 |
| Arrestare i capi | un capo noto, non un pretendente; non in armi | riuscita: capo in esilio, organizzazione −20 %; fallita: +3 % |
| Concedere | popolare con imposte sopra il minimo, o aristocratico | imposte −1 livello o accentramento −150; sollievo 250; organizzazione −15 % |
| Concedere autonomia | indipendentista o aristocratico | province autonome (cause locali ×0,3), organizzazione −30 % |
| Negoziare la resa | in armi | accettata se i ribelli valgono ≥ 50 % dello Stato, o in stallo, o organizzazione < 40 %: compromesso; rifiutata: legittimità −2 % |
| Amnistia | organizzazione ≤ 50 %, non in guerra civile | organizzazione −30 %; un'insurrezione depone le armi |
| Accogliere le richieste | — (non per il tipo religioso) | obiettivi attuati come dopo una vittoria; nessun nuovo Stato |

## 10. Reazioni dell'IA

- **Politica** (Stati non giocati): con un movimento organizzato (≥ 40 %) concede (popolare), concede l'autonomia
  (indipendentista o aristocratico con sostegno ≥ 60 %), reprime se legittimità ≥ 40 % e rapporto di forze ≥ 1, arresta;
  in armi negozia solo in stallo, o con ribelli forti quanto l'80 % dello Stato dopo almeno 3 mesi di lotta (mai nel mese
  della sollevazione).
- **Militare**: una guardia resta sempre nella capitale (l'esercito già lì, o il più vicino richiamato); al massimo 2
  eserciti per bersaglio, finché superano 1,3 volte la forza ribelle; gli altri riprendono le province tenute dai ribelli.
  Mai tutti gli eserciti su una provincia.
- **Valutazione della minaccia e risorse**: recluta solo se gli uomini ribelli superano il 60 % dei suoi e il bilancio
  previsto e la tesoreria reggono il mantenimento; non scioglie eserciti finché la rivolta è in armi.
- Deterministica: nessuna fonte casuale fuori dai flussi della simulazione.

## 11. Integrazione con l'interfaccia

- Scheda **«Rivolte»** nella scheda dello Stato (dopo «Politica»), costruita da `game::add_rebellion_tab`:
  malcontento (province scontente, le peggiori con cause e tendenza), un riquadro per movimento (tipo, fase, province,
  sostegno, organizzazione e soglia d'insurrezione, forza militare e capacità, province tenute con «proprietario
  invariato», obiettivi, cause, capo selezionabile, orientamento, collegamenti), il riquadro **«Guerra civile»** (stato,
  durata, causa, governo ufficiale e rivale, fazioni, forze, territori, obiettivi, perdite, condizioni di fine), i
  movimenti conclusi con esito.
- **Azioni** solo per lo Stato giocato: `reb:<azione>:<id>`, le stesse di `sim::rebel_actions`; ogni azione ha una riga
  con costo, requisiti, effetto e, se disabilitata, il motivo. Nessun pulsante finto (test).
- **Mappa**: province tenute dai ribelli tratteggiate nel colore delle rivolte (`game::kRebel`, rosso bruno scuro,
  distinto dal rosso delle battaglie) a piena intensità; province che sostengono un movimento in armi a metà intensità;
  aree d'influenza dei movimenti non armati deboli. Ridisegnata quando l'area di un movimento cambia.
- **Eserciti**: segnalino e miniature nel colore delle rivolte; tooltip «Esercito ribelle · nome del movimento / In
  rivolta contro … · fase»; pannello dell'esercito e battaglie con il nome del movimento.

## 12. Test

Vedi §15 per i risultati. Scenari del brief in `tests/test_rebellion.cpp` (numerati come nel brief):

| N. | Scenario | Test |
|---|---|---|
| 1 | malcontento elevato | `S01_AProvinceReachesAHighDiscontent` |
| 2 | nascita da condizioni verificabili | `S02_AMovementIsBornOfVerifiableConditions` |
| 3 | nessuna nascita senza requisiti | `S03_NoMovementWithoutTheRequirements` |
| 4 | il malcontento scende | `S04_DiscontentFallsWhenConditionsImprove` |
| 5 | diffusione a una provincia confinante | `S05_AMovementSpreadsToANeighbour`, `S05b_…` |
| 6 | perdita di sostegno | `S06_AMovementLosesSupport` |
| 7 | l'insurrezione genera eserciti | `S07_AnInsurrectionRaisesRebelArmies` |
| 8 | eserciti nel sistema militare | `S08_RebelArmiesUseTheMilitarySystem` |
| 9 | battaglia governo–ribelli | `S09_AGovernmentArmyFightsARebelArmy` |
| 10, 11 | controllo ribelle senza cambio di proprietario, riconquista | `S10_S11_…` (assedio reale, poi liberazione) |
| 12, 13 | repressione e conseguenze | `S12_S13_RepressionAndItsConsequences` |
| 14, 19 | guerra civile indipendentista, governo provvisorio | `S14_S19_…` |
| 15 | vittoria del governo | `S15_ACivilWarWonByTheGovernment` |
| 16 | vittoria dei ribelli | `S16_ACivilWarWonByTheRebels` |
| 17, 28 | compromesso; la rivolta finisce e Stato e movimento restano | `S17_S28_…` |
| 18 | successione contestata | `S18_AContestedSuccessionFeedsAConflict` |
| 20 | l'IA reagisce | `S20_TheAiReactsToRevolts` |
| 21 | l'IA non abbandona la capitale | `S21_TheAiKeepsAGuardAtTheCapital` |
| 22 | un anno con rivolte attive, motore completo, determinismo | `S22_AYearWithActiveRevolts` |
| 23 | coerenza dopo il caricamento, formato 28 | `S23_ACivilWarSurvivesASave` |
| 24 | eventi registrati | `S24_PoliticalEventsAreRecorded` |
| 25, 26 | nessun nuovo Stato, nessun cambio di proprietà | `S25_S26_…` |
| 27 | più movimenti nello stesso Stato | `S27_SeveralMovementsInOneState` |

Altri: regole, unione dei movimenti, debolezza diplomatica e nessuna guerra con altri Stati, stress con 40 movimenti in
armi, scheda «Rivolte» (solo azioni reali), tratteggio della mappa.

Regressioni corrette durante la fase:

- `test_statehood.cpp`, `TheEngineAndItsAiRunWithThePhase`: `EXPECT_GT(e.day, 0)` era sbagliato (i giorni seriali prima
  del 1970 sono negativi) → `EXPECT_NE`.
- Una condizione di unione dei movimenti impossibile (sempre falsa) corretta in `rebellion.cpp`.
- L'invariante delle occupazioni rifiutava l'assedio di una fazione in armi (trovato da S08).

## 13. Bilanciamento

Strumento: `tests/bench_rebellion.cpp` (test `RebellionBench.CostsAndBalance`, eseguito solo con
`AETERNUM_ED32_BENCH=<file.json>`; `AETERNUM_ED32_YEARS` anni). Motore completo con IA, scenario 1444, giocatore Venezia,
binario Release. Risultati grezzi: [bench_ed32.json](bench_ed32.json).

**Mondo senza interventi, 20 anni (1444–1464), tre semi:**

| Seme | Movimenti nati | Tipi | Stati con un movimento | Insurrezioni | Guerre civili | Invarianti violati |
|---|---:|---|---:|---:|---:|---:|
| 1444 | 7 | 4 popolari, 3 indipendentisti | 5 su 300 | 0 | 0 | 0 |
| 1515 | 6 | 3 popolari, 3 indipendentisti | 5 su 300 | 0 | 0 | 0 |
| 2024 | 7 | 5 popolari, 2 indipendentisti | 5 su 300 | 0 | 0 | 0 |

Tutti i movimenti si sono sciolti quando il malcontento è calato. Nessuno Stato stabile ha combattuto rivolte.

Perché nessuna insurrezione: le condizioni simulate restano miti. Fotografie ogni 5 anni:
- 30–47 Stati con stabilità negativa, ma lieve;
- al massimo 1 Stato in crisi di livello 2;
- nessuno Stato con imposte alte, perché l'IA economica le abbassa;
- **nessuna contesa per il trono in 10 anni**: le genera `sim/succession`, che ED-3.2 non tocca;
- al massimo 1 provincia oltre 450.

**Stati in crisi grave** (Castiglia, Inghilterra, Ungheria) tenuti per 5 anni a stabilità −3 e legittimità 20 %, poi
lasciati liberi, 10 anni. L'IA continua a tagliare le imposte e la politica ricalcola la crisi.

- **Ungheria**: un movimento popolare nasce nel dicembre 1444 e si estende. Nel 1446 una contesa per il trono diventa
  guerra civile e il movimento dinastico prende le armi; il popolare insorge e si unisce alla guerra. Dopo mesi di lotta
  l'IA negozia due compromessi. Nel 1448 una seconda contesa: i ribelli prendono due province e un pretendente sale al
  trono (vittoria ribelle). Dopo il rilascio della crisi i movimenti perdono sostegno e si sciolgono (novembre 1449).
  2 guerre civili, 11 mesi in armi.
- **Inghilterra**: tre opposizioni, due diventano movimenti ribelli, nessuna arriva alle armi; sciolte nel 1449.
- **Castiglia**: nessun movimento. La stabilità −3 da sola vale 300, sotto la soglia di 420, e le imposte basse la
  riducono.
- **Altri Stati**, nello stesso periodo: 8 movimenti, nessuno in armi.

Parametri ritoccati durante la fase, solo del nuovo sistema (`rebellion.json`), dopo la prima misura. Con i valori iniziali
uno Stato al fondo della stabilità non generava nemmeno un'opposizione:

| Parametro | Prima | Dopo |
|---|---:|---:|
| stabilità per punto / massimo | 70 / 210 | 100 / 300 |
| `opposition_from` | 450 | 420 |
| `support_from` / `leave_below` | 350 / 300 | 330 / 280 |
| `insurrection_support` | 550 | 500 |

Due difetti trovati dalle corse lunghe e corretti:
- l'IA negoziava un compromesso nello stesso mese della sollevazione, quindi non si combatteva mai;
- il movimento reclutava due volte nel primo mese.

**Rivoluzione astratta della politica.** `Polity::revolution` (crisi di palazzo tra fazioni, `sim/politics`) resta com'è e
convive con il nuovo sistema. Non ha territorio né eserciti; il nuovo sistema non la legge e non la scrive. Unificarle
richiederebbe di cambiare le regole della politica, fuori dal mandato di ED-3.2.

## 14. Limiti, riserve, funzionalità parziali, problemi aperti

Funzionalità **parziali**:

- **Entrate delle province ribelli**: l'economia esistente non riduce le imposte di una provincia occupata, né straniera né
  ribelle (§7). Non cambiato, per il divieto di toccare i valori economici. Le altre conseguenze (reclutamento, rinforzi,
  investimenti, produzione) valgono.
- **Ribellioni religiose**: il tipo esiste ma non può nascere, perché lo scenario non ha la religione delle province.
  Lo stesso vale per la causa culturale.
- **Rivolte militari**: nascono solo da cause simulate (fedeltà dell'esercito, sconfitte, bancarotta). Gli stipendi non
  pagati non sono simulati come tali.
- **Mappa**: tratteggio per le province tenute, in rivolta e d'influenza. Non c'è una mappa tematica dedicata al
  malcontento: i valori si leggono nella scheda «Rivolte».
- **Azioni dell'IA militare**: gli ordini contro i ribelli (`rebel_orders`) e l'IA militare esistente agiscono sugli stessi
  eserciti. `rebel_orders` dà ordini solo a eserciti fermi, ma l'IA esistente può cambiarli.

Riserve:

- **Mai visto a schermo né giocato**: scheda, tratteggio, tooltip e azioni sono verificati da test sul modello, non a
  occhio.
- In un mondo senza interventi, 20 anni × 3 semi non producono insurrezioni. È coerente con le condizioni simulate (sopra),
  ma la frequenza delle guerre civili «storiche» dipende da sistemi esterni a ED-3.2: successioni, crisi politiche,
  imposte dell'IA.
- La vittoria ribelle «per forze doppie per 3 mesi» e lo stallo usano gli uomini totali dello Stato, compresi eserciti
  lontani impegnati in guerre esterne.
- Un compromesso con un movimento dinastico non chiude la contesa per il trono: il movimento torna in tregua e può
  riprendere le armi dopo 12 mesi, come nella corsa ungherese.

Problemi aperti: nessun difetto noto non corretto nel codice di ED-3.2.

## 15. Test CI e Release

Suite complete eseguite il 3 dicembre 2026 sul codice finale, una dopo l'altra:

| Configurazione | Test | Passati | Saltati | Falliti |
|---|---:|---:|---:|---:|
| CI (`build/ci`) | 1551 | 1549 | 2 | 0 |
| Release (`build/release`) | 1551 | 1549 | 2 | 0 |

Saltati, in entrambe:
- `RebellionBench.CostsAndBalance`: benchmark, gira solo con `AETERNUM_ED32_BENCH`;
- il test che richiede `AETERNUM_GRIB_SAMPLE`: già saltato prima della fase.

Prima della fase la suite contava 1520 test (1519 + 1 saltato). Ora ce ne sono 31 in più: i 30 di `test_rebellion.cpp`
e il benchmark.

Nota: una prima esecuzione con le due suite **in parallelo** è fallita (crash della CI e `WorldMapIo.RoundTrip…` in
Release). Le due suite scrivono negli stessi file temporanei, quindi non si possono eseguire insieme. Eseguite in
sequenza sono verdi. Nella stessa esecuzione è emerso un difetto di `S03`, poi corretto: il test metteva in crisi tutto
lo Stato invece di una sola provincia.

### File creati e modificati in ED-3.2

Creati:
- `src/sim/rebels.hpp`, `src/sim/rebellion.hpp`, `src/sim/rebellion.cpp`;
- `data/rules/rebellion.json`;
- `src/game/rebellion_card.hpp`, `src/game/rebellion_card.cpp`;
- `tests/test_rebellion.cpp`, `tests/bench_rebellion.cpp`;
- `docs/reports/phase-ed-3.2/ED_3_2_REPORT.md`, `docs/reports/phase-ed-3.2/bench_ed32.json`.

Modificati:
- simulazione: `src/sim/simulation.hpp`, `src/sim/simulation.cpp`, `src/sim/save.cpp`, `src/sim/save.hpp`,
  `src/sim/military.cpp`, `src/sim/invariants.cpp`, `src/sim/engine.cpp`, `src/sim/engine.hpp`, `src/sim/ai.cpp`,
  `src/sim/diplomacy.cpp` (§3);
- interfaccia: `src/game/map_query.hpp`, `src/game/map_query.cpp`, `src/game/hud.cpp` (ordine delle schede),
  `src/app/application.cpp`, `src/app/panel_ui.cpp`, `src/app/army_ui.cpp`, `src/app/left_panels.cpp`;
- build e test: `src/CMakeLists.txt`, `tests/CMakeLists.txt`, `tests/test_simulation_lab.cpp` (31 sistemi),
  `tests/test_statehood.cpp` (asserzione sui giorni negativi);
- `ROADMAP.md`.

## 16. Benchmark

Binario Release, stessa macchina, nessun altro processo pesante. Tempi in millisecondi.

**Costo dei passi di un mese** su copie dello stato reale (media di 5), un campione all'anno nel seme 1444, 1444–1463:

| Passo | Tipico | Massimo |
|---|---:|---:|
| malcontento (`update_discontent`, tutte le province) | 4,1–5,6 | 5,6 |
| movimenti, propagazione inclusa (`update_movements`) | 0,67–1,03 | 1,03 |
| IA politica (`government_ai`) | < 0,001 senza movimenti | — |
| ordini degli eserciti (`rebel_orders`) | < 0,001 senza movimenti in armi | — |

**Stress**, 40 movimenti in armi in 40 Stati, 40 eserciti ribelli, 115 eserciti in tutto: malcontento 4,3; movimenti 2,8;
IA politica 0,35; ordini 1,76; tre mesi di motore completo 563; 0 invarianti violati.

**Impatto sulla simulazione totale**, un anno di motore completo, stesso seme, alternato due volte. Il primo processo
misurato è sempre più veloce (1,86 s), quindi conta il secondo giro:

| Variante | ms/anno |
|---|---:|
| senza il sistema | 3154 |
| con il sistema | 3203 (+1,6 %) |
| installato ma inattivo | 3151 (checksum identico a «senza») |

Corse di 20 anni: 11,0–11,5 ms per giorno simulato.

**Memoria** (stima delle strutture del sistema: nodi delle mappe, vettori, stringhe):
- mondo normale: massimo 154 KB in 20 anni (~800–900 province con malcontento non nullo);
- stress con 40 movimenti in armi: 98 KB.

Non è stata misurata la memoria del processo.

**Frame pacing**: il sistema gira nella simulazione (mensile, più un passo ogni 5 giorni che esce subito senza rivolte in
armi); il disegno aggiunge solo il tratteggio, ricaricato quando cambia l'area di un movimento. Non è stata fatta una
misura a schermo.

## 17. Preparazione per ED-3.3

Pronto da leggere, senza fondare nulla:

- `independence_candidates(state)`: movimenti indipendentisti vittoriosi con autonomia ottenuta e obiettivo «indipendenza»
  (testato).
- `Discontent::autonomy`: data dell'autonomia per provincia, la base territoriale di una secessione.
- `RebelMovement`: origine (candidata capitale), province, capo, orientamento ideologico, nome, collegamenti.
- `CivilWar::rival_government`: il governo provvisorio da trasformare in governo di uno Stato.
- La fazione `~R<id>` già combatte e controlla province; una separazione dovrà cambiare `owner`, creare una
  `world::Nation` con identità (3.1), relazioni e capitale.

Non fatto, perché appartiene a ED-3.3: creazione di Stati, cambio di proprietario, nuove identità, relazioni
diplomatiche, capitali.
