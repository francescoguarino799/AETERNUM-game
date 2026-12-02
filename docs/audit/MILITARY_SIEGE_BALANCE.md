# AETERNUM — P1.3.2: assedi e fortificazioni (2 novembre 2026)

La fase parte dalla proposta di `MILITARY_BATTLES_SIEGES.md` §3.
- **«P1.3.1»** è la fase precedente («battaglie e assedi»). Non ha cambiato la simulazione: i suoi checksum sono quelli di P1.2.9.
- **Dati:** `artifacts/military-siege-balance/`:
  - `off/`: la regola precedente;
  - `runs_rule_only/`: la sola regola nuova;
  - `runs/`: il modello consegnato, regola più IA del blocco;
  - `summary.json`, `summary_rule_only.json`.
- **Convenzioni:** «osservato» = misurato; «dedotto» = ricavato dal codice o dalle regole.

## 0. Audit preliminare

**Come funzionava** (dedotto dal codice):
- **guarnigione** = sviluppo × 300 e non cambia mai durante l'assedio;
- **avanzamento al giorno** = `max(1, min(rapporto, 2) × (0,5 + rifornimenti ÷ 2) ÷ 120)` millesimi, nullo sotto la parità;
- **resa:** solo al 100 %;
- **perdite:** degli assedianti per il logoramento dei rifornimenti e nelle battaglie di soccorso; della guarnigione nessuna.

**Che cosa limitava la durata:**

| Limite | Effetto |
|---|---|
| 120 giorni alla parità per tutte le capitali | stessa durata ovunque |
| sviluppo delle capitali 5 o 6 dappertutto (3 + 1 costiera + 2 capitale) | guarnigioni 1.500–1.800 uomini ovunque |
| margine dell'IA 1,2 × guarnigione (P1.2.5) | rapporto quasi sempre 1,2–1,3, quindi circa 95 giorni |
| rapporto al più 2 | minimo circa 60 giorni |
| rifornimenti: al più dimezzano il ritmo | massimo circa 250 giorni |
| **arrotondamento al millesimo** (nascosto) | il ritmo perde la frazione: 120 giorni ne durano 125, 330 ne durerebbero 334, e al rapporto 1,2 334 invece di 275. Più lunghi gli assedi, più grande l'errore |
| `max(1, …)` | almeno 1 millesimo al giorno, quindi al più 1.000 giorni (non era il limite effettivo) |
| **IA:** un esercito resta all'assedio solo con almeno tanti uomini quanta la guarnigione (`ai.cpp`) | appena il logoramento lo porta sotto se ne va e l'assedio è tolto: nessun blocco possibile |
| **diplomazia** (non toccata) | dopo 12 mesi di guerra chi perde chiede la pace; tutti l'accettano dopo 48 mesi; il punteggio di guerra conta lo sviluppo, quindi una capitale vale 6 punti su un regno intero, e prenderla sposta poco la guerra. Un assedio lungo può essere chiuso dalla pace (guerre al più 1.492 giorni, osservato) |

**Lo sviluppo del regno come misura delle mura** (osservato sul 1444):
- È l'unico dato che distingue le capitali: va da 5 (Timbuctù) a 349 (Ottomani).
- Non è una misura storica delle fortificazioni, ma dei mezzi per costruirle. Sbaglia proprio sulle piazzeforti più celebri:
  - Costantinopoli: regno 6, livello 1, mentre aveva le mura teodosiane;
  - Rodi (Ospitalieri): regno 6, livello 1;
  - Vienna: regno 8, livello 1;
  - Genova: regno 14, livello 1.
- In generale va meglio: Ottomani, Francia, Castiglia, Ungheria, Mamelucchi e Timuridi al livello 4; Venezia, Portogallo e Ming al 3; Napoli, Polonia e Mosca al 2.
- Il dataset non documenta fortezze, e non ne ho aggiunte (nessuna fortificazione arbitraria).
- Lo sviluppo delle province cresce un po' durante la partita, e con esso il livello: nel 1444 le capitali di livello 1/2/3/4 sono 120/47/21/13, nel 1494 95/56/29/21 (salvataggi a 50 anni, osservato).

**Problemi di bilanciamento attesi dalla proposta** (dedotti):
- guarnigioni più grandi richiedono più uomini all'IA (margine 1,2);
- assedi più lunghi significano più logoramento degli assedianti in terra nemica, quindi meno capitali prese;
- se il blocco non viene mantenuto, il logoramento della guarnigione non serve.

## 1. Modello precedente e nuovo

| | Prima (P1.3.1) | Ora (P1.3.2) |
|---|---|---|
| Piazzeforti | le capitali | le capitali (le altre province non hanno dati di fortificazione: si occupano in 30 giorni) |
| Livello | — | 1 + soglie di sviluppo del regno raggiunte (15, 40, 100) |
| Guarnigione piena | sviluppo × 300 | sviluppo × 300 + 0 / 1.000 / 2.500 / 5.000 per livello |
| Guarnigione durante l'assedio | invariata | piena meno il logoramento |
| Giorni alla parità | 120 per tutte | 100 / 160 / 240 / 330 per livello |
| Ritmo | millesimi, arrotondato | milionesimi, il resto conservato (`progress_rest`) |
| Logoramento | — | città chiusa (assedianti ≥ metà della guarnigione rimasta): −2 % ogni 30 giorni, −8 % dopo 6 mesi (carestia) |
| Rifornimenti degli assedianti | ritmo × (0,5 + rifornimenti ÷ 2) | uguale |
| Resa | al 100 % | al 100 %, oppure quando la guarnigione scende al 25 % della piena («arresa per fame») |
| IA | resta se ha uomini ≥ guarnigione | resta anche col blocco (≥ metà della guarnigione rimasta) |
| Fasi visibili | da giorni e avanzamento | uguali; la vista riporta anche livello, guarnigione piena e rimasta, perdite, giorni di blocco |
| Assedio tolto | perde l'avanzamento | perde anche il logoramento |

**Non toccati:**
- battaglie campali (`fight`, `end_battle`), morale;
- IA delle battaglie (`assess_field`);
- logoramento e rifornimenti degli eserciti;
- economia;
- rendering (i pannelli leggono `siege_view`, che ora dà la guarnigione rimasta).

**Salvataggi:** tre campi facoltativi dell'occupazione. Formato 19, nessuna migrazione. Entrano nel checksum solo se diversi da zero, quindi i salvataggi precedenti si caricano con lo stesso checksum.

## 2. Parametri introdotti (`military.json` → `sieges.fortification`)

| Parametro | Valore | Motivo (scelte di progetto provvisorie) |
|---|---|---|
| `enabled` | true | false ripristina la regola P1.1 (serve anche al confronto) |
| `realm_development` | 15, 40, 100 | separa città-stato, regni medi, grandi regni e imperi; nel 1444 120 / 47 / 21 / 13 capitali |
| `days_at_parity` | 100, 160, 240, 330 | gli obiettivi del brief: città piccole 100–150, medie 150–240, grandi capitali 240–330 |
| `extra_garrison` | 0, 1.000, 2.500, 5.000 | guarnigione piena da 1.500–1.800 a 6.500–6.800: una grande capitale chiede circa 8.000 uomini all'IA |
| `blockade_share` | 0,5 | con metà della guarnigione la città è chiusa: nessuno entra, nessuno esce |
| `attrition_monthly` | 0,02 | malattie, diserzioni, sortite: un assedio di un anno logora circa un quinto della guarnigione |
| `provisions_months` | 6 | scorte di mezzo anno |
| `famine_monthly` | 0,08 | dopo le scorte la fame: in pochi mesi la città è in ginocchio |
| `surrender_share` | 0,25 | una guarnigione ridotta a un quarto si arrende |

Controlli al caricamento:
- soglie crescenti;
- un valore per livello (soglie + 1);
- giorni positivi;
- quote nei limiti.

## 3. Risultati delle simulazioni (osservato)

Seed 1444 e 7, 10, 50 e 100 anni, `--check`, report militare.
- **Prima:** stesso eseguibile, regole con `enabled: false` (cartella `off/`). Riproduce **esattamente** i checksum di P1.3.1:

  | | seed 1444 | seed 7 |
  |---|---|---|
  | 10 anni | `e7ceffda77b1c413` | `7b0297de20d3eac1` |
  | 50 anni | `ae3ffb6df6b87bff` | `ea3afc9f172b3b07` |
  | 100 anni | `911ec28ed4880c73` | `d92a36390e2f2aed` |

- **Ora:** il modello consegnato.

### 3.1 Determinismo e coerenza
- **Invarianti:** 0 violazioni in tutte le esecuzioni del modello consegnato.
- **Salvataggio e caricamento** a 50 anni: identici (`a8a9ff00b0034836` con seed 1444, `7253ac49f5dd7718` con seed 7), e finiscono sugli stessi checksum delle esecuzioni continue.
- **Assedi senza assedianti:** 0.

### 3.2 Assedi, 100 anni

| | prima, 1444 | ora, 1444 | prima, 7 | ora, 7 |
|---|---:|---:|---:|---:|
| Assedi iniziati | 80 | 67 | 94 | 66 |
| … presi | 71 | 52 | 84 | 45 |
| … tolti | 1 | 9 | 1 | 15 |
| … chiusi dalla pace | 8 | 5 | 9 | 6 |
| Quota presi su iniziati | 89 % | 78 % | 89 % | 68 % |
| Durata dei presi: media / mediana | 94 / 92 | 136 / 126 | 94 / 93 | 137 / 126 |
| … 90° percentile / massimo | 102 / 114 | 200 / 302 | 102 / 161 | 200 / 283 |
| Capitali conquistate | 71 | 52 (−27 %) | 84 | 45 (−46 %) |
| Rese per fame | 0 | 0 | 0 | 0 |
| Uomini delle guarnigioni logorati | 0 | 13.792 | 0 | 13.053 |
| Assedianti persi al logoramento / in battaglia mentre assediano | 95.544 / 3.432 | 83.031 / 5.511 | 113.016 / 4.575 | 85.272 / 5.539 |
| Giorni di assedio con meno assedianti della guarnigione | 50 | 197 | 0 | 390 |
| Province occupate | 1.031 | 1.098 | 1.492 | 1.536 |
| Battaglie | 822 | 939 | 1.268 | 1.297 |
| Guerre concluse; durata media / massima (giorni) | 135; 1.203 / 1.492 | 132; 1.181 / 1.492 | 153; 1.229 / 1.492 | 156; 1.240 / 1.492 |
| Guerre aperte alla fine | 1 | 4 | 4 | 5 |
| Mesi-esercito senza rifornimenti pieni in terra nemica | 1.756 | 1.870 | 2.593 | 2.561 |
| Marce verso capitali nemiche | 161 | 117 | 196 | 120 |
| Perdite totali al logoramento / in battaglia | 597.473 / 288.096 | 637.871 / 299.138 | 744.633 / 388.881 | 748.252 / 446.178 |

### 3.3 10 e 50 anni

| | prima, 1444 | ora, 1444 | prima, 7 | ora, 7 |
|---|---:|---:|---:|---:|
| 10 anni: presi su iniziati | 7 / 9 | 4 / 6 | 6 / 6 | 5 / 7 |
| 10 anni: durata media / massima | 94 / 109 | 175 / 245 | 95 / 110 | 110 / 144 |
| 50 anni: presi su iniziati | 34 / 38 | 24 / 36 | 33 / 38 | 26 / 40 |
| 50 anni: durata media / mediana / massima | 94 / 93 / 113 | 151 / 133 / 302 | 93 / 94 / 121 | 121 / 124 / 205 |
| 50 anni: tolti | 0 | 9 | 0 | 11 |
| 50 anni: province occupate | 666 | 736 | 942 | 966 |

### 3.4 Quali capitali cadono (salvataggi a 50 anni)

| Livello | Capitali nel 1494 | Prese in 50 anni, seed 1444 | Prese in 50 anni, seed 7 |
|---|---:|---:|---:|
| 1 | 95 | 6 | 7 |
| 2 | 56 | 9 | 13 |
| 3 | 29 | 9 | 6 |
| 4 | 21 | 0 | 0 |

### 3.5 La sola regola, senza l'IA del blocco (`runs_rule_only/`)
- Durate e capitali prese sono quasi le stesse del modello consegnato.
- Con seed 1444 a 50 e 100 anni comparivano **151 violazioni degli invarianti**, «mercante 8 capitale negativo» (fino a −35 millesimi, dal 1472 al 1490), un'anomalia dell'economia dei mercanti (§5).
- L'IA del blocco, aggiunta dopo, è stata usata solo 2 mesi-esercito in 100 anni (`war_army_months:blockading`): l'IA assedia quasi sempre con più uomini della guarnigione.

## 4. Confronto con P1.3.1

**Raggiunto:**
- **Durate diverse.** La durata non è più uguale ovunque: media da 94 a 136 giorni, mediana da 93 a 126, 90° percentile da 102 a 200, massimo da 114–161 a 283–302.
- **Più tempo e più risorse per le capitali grandi.** Nessuna capitale di livello 4 è caduta in 50 anni; le capitali prese scendono del 27 % (seed 1444) e del 46 % (seed 7) a 100 anni.
- **Logoramento attivo.** Circa 13.000–14.000 uomini delle guarnigioni logorati in 100 anni.
- **L'IA conquista ancora:**
  - le province occupate crescono (+6 %, +3 %);
  - le battaglie crescono;
  - la durata delle guerre non cambia (media 1.181–1.240 giorni contro 1.203–1.229; massimo 1.492 = i 48 mesi della pace per esaurimento).
- **Durata esatta.** Il ritmo in milionesimi dà la durata esatta del livello (test).

**Non raggiunto nelle partite:**
- **nessun assedio oltre l'anno.** La regola lo permette (test: un blocco di livello 4 cade per fame dopo più di un anno);
- **nessuna resa per fame.**

Due cause, dedotte dai numeri:
1. L'IA attacca quasi solo capitali di livello 1–3 e quasi sempre con 1,2 volte la guarnigione. Una capitale di livello 3 a 1,2 dura circa 200 giorni.
2. Le capitali di livello 4, le uniche oltre l'anno con rifornimenti scarsi, non vengono prese: l'IA non le attacca o rinuncia.

## 5. Regressioni ed effetti indesiderati
- **Assedi tolti:** da 1 a 9 (seed 1444) e da 1 a 15 (seed 7) in 100 anni, tutti entro 53 giorni. Gli assedianti spariscono o se ne vanno. La causa non è classificata dal report: battaglie di soccorso perse (le perdite in battaglia degli assedianti crescono del 60 % e del 21 %), logoramento, ordini dell'IA. **Da indagare.**
- **Giorni d'assedio senza avanzamento** (meno assedianti della guarnigione): da 50 a 197 e da 0 a 390. Assedi più lunghi lasciano gli assedianti calare sotto la guarnigione, che però si logora a sua volta.
- **Logoramento totale:** +7 % con seed 1444, invariato con seed 7. Gli assedianti perdono meno al logoramento (−13 %, −25 %), perché ci sono meno assedi.
- **Economia dei mercanti:**
  - con la sola regola, la diversa storia della partita ha fatto comparire un capitale negativo di un mercante (seed 1444);
  - col modello consegnato non compare più, ma solo perché la storia è di nuovo cambiata;
  - **il difetto resta nel codice dei mercanti**, che questa fase non ha toccato. Candidato (dedotto, non verificato): in `merchants.cpp` gli acquisti si dimensionano sulla cassa, ma i dazi (`levy`) e il trasporto si sottraggono dopo e possono superarla di qualche millesimo;
  - da correggere a parte (economia).
- **Battaglie campali:** regole invariate. Le differenze nel numero di battaglie vengono dalle storie diverse.

## 6. Problemi ancora aperti
1. **La misura delle mura è un'approssimazione.** Costantinopoli, Rodi, Vienna e Genova risultano al livello 1. Correggerle richiede dati storici con fonti (un elenco di piazzeforti documentate), non stime.
2. **Gli assedi oltre l'anno e le rese non compaiono nelle partite.** L'IA non pianifica blocchi lunghi né assedi alle grandi capitali; la sua valutazione (P1.2.5) guarda gli uomini, non la durata.
3. **Assedi tolti:** cause da classificare (serve un contatore per causa nel report).
4. **Pace:** dopo 12 mesi chi perde chiede la pace e il punteggio di guerra pesa poco la capitale: la diplomazia può chiudere un assedio lungo.
5. **Province non capitali:** nessuna fortificazione, per mancanza di dati.
6. **Mercanti:** capitale negativo per arrotondamento o dazi (§5).
7. **Durata delle battaglie** (1–2 giorni, `MILITARY_BATTLES_SIEGES.md`): invariata, fuori da questa fase.

## 7. Raccomandazione

**Il modello è stabile tecnicamente; lo raccomando attivo, con due riserve sul bilanciamento.**
- **Stabile**, osservato:
  - deterministico (stessi checksum fra esecuzione continua e salvataggio e ricaricamento);
  - 0 violazioni degli invarianti nel modello consegnato, nessun assedio senza assedianti;
  - suite completa 738 su 738 (ci e release);
  - disattivabile per intero, e allora identico a P1.3.1.
- **Fa ciò che il brief chiede alle regole:**
  - capitali diverse per mura, guarnigione e tempi;
  - le grandi resistono (nessun livello 4 caduto in 50 anni);
  - logoramento e fasi visibili;
  - nessun limite nascosto alla durata (arrotondamento corretto, IA che mantiene il blocco).
- **Le guerre non si allungano** e l'IA continua a conquistare: province occupate stabili o in crescita.

**Riserve:**
1. **Capitali prese:** −27 % e −46 % a 100 anni. È l'effetto voluto («più tempo e risorse»), ma con seed 7 è forte. Se si vuole meno, il primo parametro da toccare è `extra_garrison` dei livelli 2–3 (dedotto: è ciò che l'IA confronta col margine 1,2), prima dei giorni.
2. **Assedi lunghi e rese:** non si vedono nelle partite perché l'IA non li cerca. Si avranno con un'IA che sappia scegliere il blocco (fase dell'IA, da autorizzare) o con mura storiche documentate.

## Test
- **`tests/test_siege_balance.cpp`**, 8 test nuovi:
  - livelli dal regno;
  - durata esatta a ogni livello, alla parità e al doppio;
  - blocco, logoramento e carestia, con caduta dopo più di un anno;
  - resa;
  - assedio tolto e rifornimenti;
  - regola spenta uguale a prima;
  - controlli delle regole;
  - IA che mantiene il blocco.
- **Test esistenti aggiornati** alla nuova semantica (ritmo in milionesimi, guarnigione per livello): `test_battles_sieges.cpp` (3) e `test_liberation.cpp` (1).
- **Suite complete:** 738 su 738, ci e release (`artifacts/military-siege-balance/ctest_*.log`).


---

# P1.3.3: completamento degli assedi e correzione dei mercanti (2 novembre 2026)

- **Dati:** `artifacts/military-p1.3.3/`:
  - `diag_p132/` e `p132/`: il modello di P1.3.2 con la diagnostica nuova; riproduce esattamente i checksum di P1.3.2, per esempio `b157ccf19e2f9a90` e `7bd965e45965e27b` a 100 anni;
  - `p133m/`: P1.3.2 più la sola correzione dei mercanti;
  - `p133/`: P1.3.3 consegnata;
  - `p133_first/`: la prima versione dell'IA, senza `relief_days`, scartata (§P3.3);
  - `probe/`: la ricostruzione del difetto dei mercanti;
  - `summary.json`, `summarize.js`.
- **Convenzioni:** «osservato» = misurato; «dedotto» = ricavato dal codice o dalle regole.

## P1. Problemi individuati

1. **Nessun assedio oltre l'anno, nessuna resa** (P1.3.2). Osservato:
   - l'IA attaccava solo con 1,2 volte la guarnigione e restava solo con la guarnigione o con il blocco (`blockading` 1–2 mesi-esercito in 100 anni);
   - non valutava il tempo né il soccorso.
2. **Assedi interrotti senza causa nota.** Con la diagnostica nuova, sul modello di P1.3.2 (100 anni):

   | | seed 1444 | seed 7 |
   |---|---|---|
   | Interruzioni | 9 | 15 |
   | Ritirata dopo una battaglia persa | 7 | 10 |
   | Distrutto in battaglia | 1 | 1 |
   | Partito per ordine dell'IA | 1 | 4 |
   | Entro 53 giorni | tutte | tutte |

   Quasi tutte sono **assedi senza speranza**:
   - i Mamelucchi davanti a Tabriz (livello 4, guarnigione 6.500) tornano **otto volte** con eserciti sempre più piccoli (9.781, 7.684, 6.785… fino a 2.038 uomini), con i rifornimenti fra il 7 e il 26 %, senza avanzare; ogni volta un soccorso li respinge;
   - lo stesso schema ad Hanoi (Champa contro Đại Việt, 1.091–1.871 uomini contro 6.500) e a Luang Prabang.
3. **Capitale negativo di un mercante** (§P4).

## P2. Diagnostica degli assedi interrotti (report militare)

**Che cosa registra:** per ogni assedio interrotto (tolto, o finito con altri eserciti presenti):
- provincia, assediante, assediato;
- inizio, fine, durata, livello, avanzamento;
- assedianti e guarnigione all'inizio e alla fine;
- rifornimenti medi e minimi;
- giorni con nemici presenti e giorni con battaglie (il giorno finale compreso);
- giorni di blocco;
- se è del giocatore;
- la **causa**.

**Cause:** sono decise dalla sorte del più numeroso degli assedianti del giorno prima. Elenco in `docs/simulation.md`: distrutto in battaglia, ritirata dopo una battaglia, distrutto dal logoramento, sciolto, unito ad altri, partito per ordine dell'IA o del giocatore, rientro forzato, provincia passata di mano, combattimento, altri presenti.

**Effetti sulla simulazione:** è diagnostica del report. Si disattiva non chiedendo il report e non cambia la simulazione: test `SiegeBalance.InterruptionsHaveTheirCause`, stesso checksum con e senza osservazione; checksum di P1.3.2 riprodotti.

**Aggiunto al report anche:**
- il controllo dei **teletrasporti**: un esercito oggi in una provincia non confinante con quella di ieri;
- i contatori dei mercanti.

**Limite:** le cartelle `p132/`, `diag_p132/` e `p133m/` sono state prodotte prima di contare il giorno finale nei «giorni con battaglie». Le cause non cambiano.

## P3. IA strategica degli assedi (`military.json` → `ai_sieges`)

### P3.1 Il modello
- **Previsione:** `sim::forecast_siege` simula l'assedio con le regole di P1.3.2 giorno per giorno: ritmo in milionesimi, blocco, logoramento e carestia, resa, e il logoramento degli assedianti senza rifornimenti. Non cambia nulla.
- **Informazioni usate dall'IA:** solo ciò che vede (guarnigione rimasta, assedianti e loro rifornimenti, eserciti sulla mappa) e la durata possibile della guerra.
- **Scelte:**
  - **attaccare subito:** P1.2.5 consiglia e la città cade prima della fine possibile della guerra;
  - **raccogliere rinforzi:** P1.2.5 rinvia, ed è in tempo;
  - **iniziare un blocco:** troppo pochi per premere, almeno 1,2 volte gli uomini del blocco, potenza contro i difensori e **contro ogni nemico che può arrivare entro 60 giorni** (`relief_days`), caduta prevista in tempo;
  - **mantenere un blocco prolungato:** ogni mese, finché la città resta chiusa e cadrebbe in tempo;
  - **abbandonare:** non finirebbe in tempo, gli assedianti non chiudono più la città, o il soccorso rende le probabilità disperate;
  - **cambiare obiettivo:** in tutti questi casi, e una capitale fino a 30 giorni più lontana della provincia aperta più vicina resta preferita.
- **Nessun vantaggio nascosto:** le regole dell'assedio e delle battaglie non cambiano. L'IA di P1.3.2 si riottiene con `enabled: false` (i test `AiCapitals.*` di P1.2.5 girano così).

### P3.2 Parametri

| Parametro | Valore | Motivo (scelta di progetto provvisoria) |
|---|---|---|
| `planning_supply` | 0,5 | rifornimenti attesi in terra nemica prima di arrivarci |
| `war_horizon_months` | 48 | l'esaurimento di `diplomacy.json`: oltre, la pace è certa |
| `min_horizon_days` | 120 | anche una guerra «vecchia» lascia qualche mese |
| `blockade_margin` | 1,2 | come il margine di P1.2.5, sugli uomini che il blocco chiede |
| `capital_preference_days` | 30 | una capitale vale qualche settimana di marcia in più |
| `relief_days` | 60 | un blocco dura mesi: il soccorso è il modo in cui si rompe (§P3.3) |

### P3.3 La versione scartata (osservato, `p133_first/`)
- **Il problema:** senza `relief_days` l'IA pianificava blocchi anche contro le grandi capitali difese da eserciti grandi ma non vicinissimi:
  - assedi iniziati 129 e 137 (contro 67 e 66);
  - interrotti 44 e 63;
  - quota di successo 0,57 e 0,48;
  - 33 e 51 interruzioni su capitali di livello 4, quasi tutte blocchi respinti da un soccorso o ritirati vedendolo arrivare.
- **La correzione:** con `relief_days` il blocco deve reggere contro tutti i nemici raggiungibili in 60 giorni.

## P4. Mercanti: il capitale negativo

**Ricostruzione** (sonda temporanea, solo fuori dal codice consegnato: `probe/`):
1. Ogni variazione del capitale passa da `trace_capital`, e il money report la riconcilia.
2. La sonda ha stampato ogni variazione che lascia un capitale sotto zero, e l'interno dell'operazione.
3. **La transazione:** 1472, casa di Hordaland (mercante 8, moneta norvegese alla pari), un'operazione di libero commercio di sale da Åland a Brest:
   - 0,206 unità, cassa 77 millesimi;
   - costo stimato 33; costo reale 228 (acquisto 108, trasporto 18, dazi 102);
   - ricavo 116, capitale finale −35.
4. **Il meccanismo:**
   - con i dazi c'è un affare per Stato acquirente (15), e ogni lotto (14) di ogni affare arrotonda per eccesso acquisto e dazio;
   - la riserva (3 per lotto + 2) e il controllo del margine contavano un solo giro di arrotondamenti.
5. **L'ipotesi iniziale era sbagliata:** «dazi e trasporto sottratti dopo aver speso tutta la cassa». Dazi e trasporto si pagavano prima della vendita come previsto; era la somma degli arrotondamenti a superare la cassa e a rendere l'operazione in perdita.

**Correzione** (`merchants.cpp`, `docs/merchants.md` «Cassa e arrotondamenti»):
- ogni operazione è prezzata per intero prima di pagare qualunque cosa, con gli stessi arrotondamenti del pagamento;
- si fa solo se la cassa la paga tutta e, per il libero commercio, se ricava più di quanto spende; altrimenti viene ridotta (al più tre volte) o non si fa;
- niente si muove prima: tutto o niente;
- la cassa spendibile è arrotondata per difetto nella moneta dell'attore (`spendable`);
- nessun limite indiscriminato: il capitale non viene mai corretto a posteriori.

**Quanto pesava** (osservato in `p133/`): le operazioni scartate «in perdita» sono 56, 5.024 e 27.332 (seed 1444, a 10, 50 e 100 anni) e 478, 7.126 e 37.835 (seed 7). Erano tutte operazioni che prima si facevano in perdita (centinaia l'anno, piccole). Nessuna è scartata per cassa insufficiente: la riduzione basta sempre.

**Conservazione del denaro:**
- nei test, il saldo commerciale degli Stati, i dazi e i margini degli attori sommano a zero ogni mese;
- nelle simulazioni, il money report riconcilia ogni tesoro e ogni capitale (30.000 righe a 100 anni, residuo 0).

## P5. Risultati delle simulazioni (osservato)

**Determinismo e coerenza** (tutte le esecuzioni di `p133/`):
- 0 violazioni degli invarianti; 0 capitali di mercanti negativi;
- 0 teletrasporti, 0 mosse illegali, 0 assedi senza assedianti;
- salvataggio e caricamento a 50 anni identici (`833b7cc372584bed` con seed 1444, `292d8f886c8140aa` con seed 7), con gli stessi checksum finali delle esecuzioni continue.

### 100 anni

| | P1.3.2, 1444 | solo mercanti, 1444 | **P1.3.3, 1444** | P1.3.2, 7 | solo mercanti, 7 | **P1.3.3, 7** |
|---|---:|---:|---:|---:|---:|---:|
| Assedi iniziati | 67 | 54 | **80** | 66 | 62 | **96** |
| … presi | 52 | 47 | **58** | 45 | 42 | **62** |
| … interrotti | 9 | 1 | **16** | 15 | 12 | **27** |
| … chiusi dalla pace | 5 | 6 | 6 | 6 | 8 | 6 |
| Rese per fame | 0 | 0 | 0 | 0 | 0 | 0 |
| Quota di successo | 0,78 | 0,87 | **0,73** | 0,68 | 0,68 | **0,65** |
| Durata media / mediana / massima | 136 / 126 / 302 | 146 / 129 / 307 | **167 / 141 / 456** | 137 / 126 / 283 | 135 / 126 / 227 | **164 / 142 / 568** |
| Capitali conquistate | 52 | 47 | **58** | 45 | 42 | **62** |
| Province occupate | 1.098 | 1.269 | 1.127 | 1.536 | 1.419 | **1.160** |
| Assedianti persi: logoramento / battaglia | 83.031 / 5.511 | 89.351 / 4.567 | 138.968 / 16.157 | 85.272 / 5.539 | 95.409 / 5.781 | 137.963 / 19.846 |
| Guarnigioni logorate | 13.792 | 15.777 | **34.970** | 13.053 | 13.097 | **39.283** |
| Guerre concluse; durata media / massima | 132; 1.181 / 1.492 | 144; 1.182 / 1.492 | 142; 1.186 / 1.492 | 156; 1.240 / 1.492 | 146; 1.197 / 1.492 | 143; 1.213 / 1.492 |
| Mesi-esercito di blocco | 2 | 1 | 30 | 1 | 1 | 39 |
| Blocchi pianificati | — | — | 10 | — | — | 10 |
| Assedi abbandonati dall'IA: soccorso / troppo lungo / troppo deboli | — | — | 2 / 1 / 2 | — | — | 5 / 2 / 1 |
| Cause delle interruzioni | battaglia 7+1, IA 1 | IA 1 | battaglia 13, IA 3 | battaglia 10+1, IA 4 | battaglia 9+1, IA 2 | battaglia 18+1, IA 8 |

### 10 e 50 anni (P1.3.2 → P1.3.3)

| | seed 1444 | seed 7 |
|---|---|---|
| 10 anni: presi su iniziati | 4/6 → 7/20 | 5/7 → 5/12 |
| 10 anni: durata massima | 245 → 252 | 144 → 262 |
| 50 anni: presi su iniziati | 24/36 → 31/51 | 26/40 → 32/58 |
| 50 anni: durata massima | 302 → 456 | 205 → 568 |
| 50 anni: interrotti | 9 → 15 | 11 → 21 |
| 50 anni: capitali | 24 → 31 | 26 → 32 |
| 50 anni: province occupate | 736 → 758 | 966 → 825 |

**Assedi oltre l'anno.** Ora ci sono, a 100 anni: 4 assedi con seed 1444 (367, 376, 417 e 456 giorni) e 2 con seed 7 (365 e 568) durano un anno o più. Il più lungo: Novgorod (seed 7, Norvegia contro Novgorod), 568 giorni, di cui **433 di solo blocco** con meno assedianti della guarnigione. La guarnigione si logora, l'assedio riprende ad avanzare e la città cade. Il Cairo (seed 1444) resiste 456 giorni a un assedio pieno (livello 4).

## P6. Confronto e lettura
- **Mercanti:** il difetto è chiuso. La sola correzione cambia la storia delle partite (checksum diversi) ma non il quadro militare: con seed 1444 meno assedi e più province, con seed 7 simili.
- **IA:**
  - più capitali conquistate (+12 % e +38 % a 100 anni rispetto a P1.3.2);
  - assedi più lunghi e diversi, oltre l'anno quando il blocco è possibile;
  - l'IA ora mantiene davvero i blocchi (30–39 mesi-esercito contro 1–2) e li abbandona per ragioni registrate.
- **Il prezzo:**
  - più assedi interrotti (da 9 a 16 e da 15 a 27);
  - quota di successo leggermente più bassa (0,73 e 0,65);
  - più perdite degli assedianti, soprattutto in battaglia contro i soccorsi;
  - con seed 7, meno province aperte occupate (−24 % rispetto a P1.3.2).
- **Guerre:** stessa durata, stesso numero.

## P7. Problemi ancora aperti
1. **Rese per fame mai osservate nelle partite finali.** La regola le permette (test `AWornGarrisonSurrenders`, `ABlockadeWearsTheGarrisonDownAndALongSiegeEnds`) e la prima versione dell'IA ne ha prodotta una. Nella versione finale l'avanzamento arriva prima della resa: la guarnigione deve scendere al 25 %, e a quel punto gli assedianti premono già.
2. **Assedi interrotti:** restano soprattutto battaglie di soccorso perse. Dopo l'inizio, la decisione di abbandonare per soccorso guarda i 30 giorni del campo aperto; un soccorso che arriva in meno di un mese non viene sempre anticipato.
3. **Province occupate in calo con seed 7:** gli eserciti impegnati in blocchi lunghi non occupano province aperte; da valutare con `capital_preference_days` e `relief_days`.
4. **Fortezze storiche:** la misura dal regno resta (ricerca in `HISTORICAL_FORTIFICATIONS_RESEARCH.md`). Le grandi fortezze non capitali (Belgrado, Candia, Smolensk…) cadono come province aperte.
5. **Pace:** la diplomazia può ancora chiudere un assedio lungo dopo 12 mesi di guerra (non toccata).

## P8. Test (tutti passati)
- **`tests/test_merchant_cash.cpp`** (7, nuovi):
  - cassa sufficiente;
  - senza cassa;
  - molti lotti e più Stati acquirenti con dazi (fallisce con il codice precedente: «un'operazione in perdita»);
  - trasporto;
  - più operazioni nello stesso mese;
  - arrotondamenti fra valute;
  - acquisti e vendite insieme.
- **`tests/test_siege_balance.cpp`** (7 nuovi, 15 in tutto):
  - blocco pianificato dove non si può premere;
  - attacco quando si arriva in tempo;
  - nessun assedio più lungo della guerra;
  - abbandono per soccorso e per tempo;
  - previsione uguale alle regole;
  - nessun blocco contro un soccorso a 46 giorni, sì con `relief_days` a 20;
  - cause delle interruzioni e report che non cambia la simulazione.
- **`tests/test_ai_capitals.cpp`:** 2 test di P1.2.5 girano con `ai_sieges.enabled: false` (con la pianificazione nuova quegli uomini fanno un blocco, verificato altrove).
- **Suite completa:** 752 su 752, ci e release (`artifacts/military-p1.3.3/ctest_*.log`).


---

# P1.3.4: fortezze storiche, bilanciamento strategico, rese per fame

- **Dati:** `artifacts/military-p1.3.4/`:
  - `p133/`: P1.3.3 con la diagnostica nuova (stessi checksum di P1.3.3);
  - `p133m/`: l'IA di P1.3.2 con la correzione dei mercanti e la diagnostica;
  - `variant_*`: le varianti dell'IA a 100 anni;
  - `p134/`: P1.3.4 consegnata.
- **Ricerca storica:** `HISTORICAL_FORTIFICATIONS_RESEARCH.md`, rivista con fonti lette direttamente.

## Q1. Fortificazioni provinciali: modello proposto (NON implementato)

Il brief chiede di presentare prima le decisioni architetturali importanti. Questa lo è, per tre ragioni:
- introduce uno **stato persistente nuovo per provincia**: formato del salvataggio 20 e checksum;
- introduce **costi di costruzione e manutenzione**: l'economia, che in questa fase non va toccata senza un'anomalia;
- introduce un **calendario storico**.

Qui c'è il progetto; nessuna riga di codice.

### Q1.1 Dati iniziali documentati
- **Un file di dati** `data/history/fortifications.json` con voci documentate:
  - provincia, nome storico;
  - periodo (`from`, `to`), livello;
  - caratteristiche, fonte (URL o opera), confidenza.
- **Ammesse solo voci con confidenza almeno media** e fatti «letti alla fonte» (ricerca: `HISTORICAL_FORTIFICATIONS_RESEARCH.md`). Senza voce, nessun livello inventato.
- **Criterio dei livelli**, da approvare, dalle caratteristiche documentate e non dalla fama:

  | Livello | Caratteristiche documentate | Esempi nel 1444 (proposta, da confermare) |
  |---|---|---|
  | 1 | cinta urbana semplice, oppure fortezza in legno e terra | Smolensk (legno e terra) |
  | 2 | cinta medievale in pietra con molte torri, fossato, oppure grande castello | Vienna (19 torri, fossato, rinforzi del XV secolo), Genova (cinte del XII–XIV secolo), Rodi (torri quadrate, fausse-braye, fossato), Gibilterra (castello del 1333 e mura), Candia (cinta arabo-bizantina) |
  | 3 | sistema medievale eccezionale a più linee, oppure opere già adattate all'artiglieria | Costantinopoli (triplice linea teodosiana restaurata nel 1433–44), Belgrado (doppia cinta con torri e fossato, castello con ponte levatoio) |
  | 4 | fronte bastionato completo «alla moderna» con opere esterne | **nessuno nel 1444**: tutte le opere bastionate documentate sono posteriori (Rodi dopo il 1480, Vienna 1531–1672, Genova 1536–1553 e 1626–1633, Candia dal 1462 al XVI secolo, Belgrado 1688 e 1717–1739) |

- **Famagosta:** resta senza livello finché le difese genovesi del 1444 non sono documentate (confidenza media, dettagli mancanti).

### Q1.2 Stato nel gioco
- **Per provincia:**
  - `livello` (0–4);
  - `condizione` (millesimi delle mura intatte);
  - `lavori` in corso (livello obiettivo, giorni rimasti);
  - `origine` (documentata, costruita, regola della capitale).
- **Regola dell'assedio:** invariata. Una provincia è piazzaforte se il suo livello è almeno 1; giorni alla parità e guarnigione aggiunta per livello come in P1.3.2; blocco, logoramento, carestia e resa uguali.
- **Capitali senza voce documentata:** mantengono il livello dal regno di P1.3.2, per continuità; con una voce documentata vale la voce. Le province non capitali senza voce né costruzione restano aperte.
- **Danni:**
  - un assedio che entra nella breccia (avanzamento oltre `pressure`) riduce la condizione, per esempio a metà alla presa;
  - con mura danneggiate i giorni alla parità calano in proporzione, per esempio × (0,5 + condizione ÷ 2).
- **Riparazioni:** lente e gratuite fuori assedio (per esempio il 5 % al mese) oppure a pagamento (decisione D2).

### Q1.3 Costruzione ed evoluzione
- **Costruzione:** un'azione per il giocatore e per l'IA, «fortificare» una provincia propria controllata e non assediata, un livello per volta, con costo, durata e manutenzione mensile per livello. È una **voce economica nuova** (decisione D2).
- **IA:** fortifica province di confine verso vicini più forti, se il tesoro lo consente.
- **Evoluzione storica senza copione:**
  - il livello 4 (bastioni) è costruibile solo da una data configurabile, per esempio il 1500;
  - la data va ricavata dalla cronologia documentata: le prime opere bastionate della ricerca sono dopo il 1480;
  - le voci documentate successive al 1444 (Vienna bastionata dal 1531, Genova dal 1536…) **non si applicano da sole**: la storia della partita diverge. Servono solo come riferimento e come suggerimento all'IA (decisione D3).

### Q1.4 Compatibilità e test previsti
- **Salvataggi:** formato 20, mappa `fortifications` facoltativa. Un salvataggio vecchio la riceve all'avvio dai dati e dalla regola delle capitali; il checksum include le voci solo se diverse dallo stato iniziale.
- **Test previsti:** livello dai dati e dalla data; provincia non capitale assediata; capitale senza voce con la regola del regno; danni e riparazioni; costruzione con costo e tempo; livello 4 solo dopo la data; salvataggio e caricamento; IA che costruisce solo con il tesoro.

### Q1.5 Decisioni da prendere
- **D1:** il criterio dei livelli e le prime voci, da confermare una per una.
- **D2:** costi di costruzione e manutenzione nell'economia, oppure solo tempo.
- **D3:** opere storiche come eventi automatici (sconsigliato), oppure solo come riferimento.
- **D4:** capitali senza voce: la regola del regno (raccomandato), oppure un livello 1 uniforme.
- **D5:** quando implementare: richiede anche l'interfaccia (scheda della provincia, segno sulla mappa).

## Q2. Il calo delle province occupate

### Q2.1 Diagnosi (osservato, 100 anni, seed 7)

| Fonte | Province occupate |
|---|---:|
| P1.3.2 | 1.536 |
| solo correzione dei mercanti, con l'IA di P1.3.2 | 1.419 (−8 %, solo per storia diversa) |
| P1.3.3 | 1.160 (−18 % rispetto all'IA di P1.3.2) |

Giorni-esercito degli Stati in guerra (diagnostica nuova `war_army_days`):

| | IA di P1.3.2 | P1.3.3 |
|---|---:|---:|
| ad assediare o bloccare | 2,1 % | 4,3 % |
| ad occupare province aperte | 21,9 % | 18,1 % |
| in marcia | 15,0 % | 14,4 % |
| fermi (nessun obiettivo, morale, rientri) | 60,8 % | 62,8 % |
| eserciti in assedio nello stesso giorno, al massimo | 4 | 4 |

**Lettura:**
- Gli eserciti negli assedi non sono mai molti (al più 4 al giorno), e i fermi sono il 60 % in entrambe le versioni: **gli eserciti disponibili non mancano**.
- Il calo viene dagli **eserciti attivi** sottratti alle occupazioni: −17 % di giorni d'occupazione, pari al −18 % di province.
- La causa è la preferenza per le capitali di P1.3.3 (`capital_preference_days` 30): una capitale fino a 30 giorni più lontana della provincia aperta più vicina veniva pesata per prima. È successo 459–647 volte in 50 anni (`siege_choice:capital_weighed_on_preference`).
- È un peso introdotto in P1.3.3 **senza una giustificazione nei dati**. Il punteggio di guerra conta lo sviluppo occupato, che una provincia aperta dà in 30 giorni e una capitale fortificata in mesi.

### Q2.2 Varianti provate (100 anni, `variant_*`)

| | province 1444 | capitali 1444 | successo 1444 | interrotti 1444 | province 7 | capitali 7 | successo 7 | interrotti 7 | durata massima 1444 / 7 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---|
| P1.3.3 | 1.127 | 58 | 0,72 | 16 | 1.160 | 62 | 0,65 | 27 | 456 / 568 |
| A: convenienza, peso 2 | 1.279 | 31 | 0,79 | 4 | 1.517 | 45 | 0,73 | 15 | 462 / 425 |
| B: convenienza, peso 4 | 1.113 | 50 | 0,86 | 0 | 1.203 | 55 | 0,86 | 5 | 462 / 659 |
| **C: nessuna preferenza** | **1.383** | **58** | **0,77** | **10** | **1.438** | **51** | **0,88** | **4** | **325 / 514** |
| D: C con convenienza a peso 4 | 1.233 | 63 | 0,73 | 13 | 1.448 | 55 | 0,82 | 5 | 325 / 398 |

- **Convenienza** (`capital_value_weight`): una capitale resta l'obiettivo solo se sviluppo × peso, diviso i giorni di marcia e d'assedio previsti, non è inferiore allo sviluppo della provincia aperta più vicina diviso i giorni di marcia e occupazione.
- **Con la preferenza a 0** il controllo di convenienza interviene 3–4 volte in 100 anni e non migliora il quadro (D contro C): le differenze sono divergenza delle partite.

**Scelta (implementata):** `capital_preference_days` = 0, convenienza spenta (disponibile, documentata).
- L'IA decide ancora che una capitale **non conviene** con gli strumenti di P1.3.3: tempo della guerra, soccorsi, uomini.
- Ora sceglie la capitale solo quando è vicina quanto la provincia aperta più vicina.
- Nessun bonus nascosto: si toglie un peso, non se ne aggiunge uno.

### Q2.3 Risultati (osservato, `p134/` contro `p133/`, stesse misure)

| 100 anni | P1.3.3, 1444 | **P1.3.4, 1444** | P1.3.3, 7 | **P1.3.4, 7** |
|---|---:|---:|---:|---:|
| Assedi iniziati | 80 | 75 | 96 | 58 |
| … presi (= capitali conquistate) | 58 | 58 | 62 | 51 |
| … interrotti | 16 | 10 | 27 | 4 |
| … chiusi dalla pace | 6 | 7 | 6 | 3 |
| Rese per fame; assedi arrivati al 25 % | 0; 0 | 0; 0 | 0; 0 | 0; 0 |
| Quota di successo | 0,72 | **0,77** | 0,65 | **0,88** |
| Durata media / massima | 167 / 456 | 146 / 325 | 164 / 568 | 155 / 514 |
| Province occupate | 1.127 | **1.383** | 1.160 | **1.438** |
| Assedianti persi: logoramento / battaglia | 138.968 / 16.157 | 96.172 / 6.512 | 137.963 / 19.846 | 101.783 / 5.292 |
| Guarnigioni logorate | 34.970 | 19.486 | 39.283 | 17.596 |
| Giorni-esercito: assedi / occupazioni / fermi | 3,9 / 17,6 / 63,6 % | 2,8 / 20,9 / 60,9 % | 4,3 / 18,1 / 62,8 % | 2,3 / 20,7 / 61,7 % |
| Eserciti in assedio nello stesso giorno, al massimo | 4 | 3 | 4 | 5 |
| Guerre concluse; durata media / massima | 142; 1.186 / 1.492 | 150; 1.217 / 1.492 | 143; 1.213 / 1.492 | 152; 1.213 / 1.492 |

| 10 e 50 anni, P1.3.3 → P1.3.4 | seed 1444 | seed 7 |
|---|---|---|
| 10 anni: presi su iniziati | 7/20 → 5/6 | 5/12 → 4/6 |
| 10 anni: province | 130 → 170 | 244 → 281 |
| 50 anni: presi su iniziati | 31/51 → 26/36 | 32/58 → 22/29 |
| 50 anni: interrotti | 15 → 7 | 21 → 3 |
| 50 anni: province | 758 → 842 | 825 → 899 |
| 50 anni: durata massima | 456 → 325 | 568 → 229 |

**Fortezze conquistate:** le piazzeforti sono ancora solo le capitali (Q1 non è implementato), quindi le fortezze conquistate coincidono con le capitali.

**Assedi oltre l'anno:** restano, a 100 anni:
- Granada (seed 7, Castiglia), 514 giorni, di cui 376 di solo blocco, presa;
- Novgorod (seed 1444, Norvegia), 423 giorni, tolto al 57 %.

A 50 anni nessuno supera l'anno.

**Coerenza ed economia** (tutte le esecuzioni di `p134/`):
- 0 violazioni degli invarianti, 0 capitali di mercanti negativi;
- denaro riconciliato dal money report (residuo 0);
- 0 teletrasporti, 0 assedi senza assedianti;
- salvataggio e caricamento a 50 anni identici (`a55c7e4ce79f3345` con seed 1444, `3e4c91228c919985` con seed 7), con gli stessi checksum finali delle esecuzioni continue (`119d4f0cb01c06bd`, `e9da7350abe15112`);
- l'economia non è stata toccata.

### Q2.4 Lettura
- **Equilibrio più credibile:**
  - le province occupate tornano ai livelli di P1.3.2 o li superano (1.383 contro 1.269 con seed 1444, 1.438 contro 1.419 con seed 7);
  - con seed 1444 le capitali restano quelle di P1.3.3 (58); con seed 7 scendono da 62 a 51, sempre sopra P1.3.2 (42);
  - gli assedi che si fanno riescono molto più spesso (0,77 e 0,88), e le interruzioni crollano (da 27 a 4 con seed 7).
- **Assedi lunghi:** restano (514 e 423 giorni), ma sono meno: le capitali lontane non vengono più inseguite a scapito delle province aperte.
- **Perdite:** gli assedianti perdono circa un terzo in meno al logoramento e due terzi in meno in battaglia.

## Q4. Modifiche implementate in P1.3.4
- **IA:** `capital_preference_days` da 30 a 0 (`military.json`, valore predefinito nel codice), dopo il confronto di quattro varianti.
- **IA:** controllo di convenienza `capital_value_weight` (spento) e contatori delle scelte (`siege_choice:*`), solo diagnostica.
- **Report militare:**
  - registro di ogni assedio (`sieges.log`): guarnigione piena, finale e ogni 30 giorni, giorno del 25 %, giorni sotto la guarnigione, giorni di blocco, battaglie, esito;
  - giorni-esercito per attività (`war_army_days`);
  - massimo di eserciti in assedio in un giorno;
  - tutto fuori dalla simulazione: stessi checksum di P1.3.3.
- **Regola degli assedi:** invariata. L'opzione «resa dopo N mesi di carestia», scritta durante l'indagine, è stata tolta (§Q3).
- **Test:**
  - `SiegeBalance.WhenFamineEndsASiege`: griglia di forze e rifornimenti, dove si arriva alla resa;
  - `SiegeBalance.TheNearestOpenTargetComesFirst`;
  - i test del piano d'assedio usano esplicitamente la preferenza di 30 giorni, perché verificano il piano e non la scelta dell'obiettivo.
- **Suite complete:** 754 su 754 in ci e in release (`artifacts/military-p1.3.4/ctest_*.log`).

## Q5. Problemi ancora aperti
1. **Fortificazioni provinciali:** progetto pronto (§Q1), non implementato. Servono le decisioni D1–D5.
2. **Rese per fame:** la regola funziona ma chiede circa 660 giorni di blocco. Se debbano essere più rapide è una scelta di bilanciamento.
3. **Eserciti fermi in guerra:** circa il 60 % dei giorni-esercito, invariato da P1.2.8. È il serbatoio vero delle campagne territoriali, ma riguarda l'IA generale, non gli assedi.
4. **Assedi interrotti:** ancora 10 con seed 1444, quasi tutti per ritirata dopo un soccorso.
5. **Ricerca storica:**
   - restano da verificare i detentori di Vienna e Genova nel 1444, le difese genovesi di Famagosta e il passaggio di Gibilterra a Granada (1374 o 1411);
   - le pagine UNESCO non sono leggibili da qui.

## Q3. Rese per fame: diagnosi

**Registro di ogni assedio** (report militare, `sieges.log`):
- guarnigione piena e finale, guarnigione ogni 30 giorni;
- giorni di blocco e giorni con assedianti inferiori alla guarnigione;
- giorno in cui si raggiunge il 25 %;
- esito, giorni con battaglie.

**Osservato** (`p133/`, 50 anni):
- nessun assedio raggiunge il 25 %;
- il logoramento massimo è del 58 % (Il Cairo, 456 giorni, presa per avanzamento) e del 67 % (Novgorod, 568 giorni, presa per avanzamento con la guarnigione al 33 %).

**La regola, provata su tutte le combinazioni** (`forecast_siege`, livello 4, assedianti dal 50 al 100 % della guarnigione piena, rifornimenti da 0 a 100 %, test `SiegeBalance.WhenFamineEndsASiege`):

| Assedianti | Esito |
|---|---|
| riforniti | sempre **presa per avanzamento** (fra 291 e 629 giorni): la guarnigione si logora fino a loro, l'assedio riprende e finisce prima del 25 % |
| a rifornimenti parziali, che calano meno della guarnigione | **resa per fame, sempre dopo circa 660 giorni**: 6 mesi di scorte al 2 % e poi l'8 % al mese fino al 25 %, a ogni livello |
| troppo pochi e affamati | perdono il blocco: nessuna fine |

**Diagnosi:** la regola funziona. Nelle partite la resa non avviene per due ragioni:
- chiede **quasi due anni di blocco continuo** (l'assedio più lungo osservato dura 568 giorni);
- l'IA pianifica e mantiene solo assedi che finiscono entro il tempo che la guerra può ancora durare (48 mesi dal suo inizio).

Nessuna condizione impedisce la resa per errore. **Nessuna modifica alla regola**, come chiede il brief. Un'opzione «resa dopo N mesi di carestia», scritta durante l'indagine, è stata **tolta**: non correggeva un difetto, avrebbe solo fatto comparire rese.

**Da decidere:** se due anni sono il tempo giusto per una resa per fame. È una scelta di bilanciamento (`provisions_months`, `famine_monthly`, `surrender_share`), non un difetto.
