# AETERNUM — Simulazione economica di lungo periodo (P0.2, 29 ottobre 2026)

Verifica diagnostica dell'economia su orizzonti da 1 a 100 anni.

**Cosa non è stato toccato:** codice di gameplay, parametri e dati.

**Dove sono log e misure:** [`artifacts/economy-long-run/`](../../artifacts/economy-long-run/), una
cartella nuova e non versionata.

**Come leggere i numeri:**
- gli importi sono in ducati di conto (d.c.);
- «osservato» indica una misura letta dagli output;
- «dedotto» indica un calcolo o un'ipotesi fatti a partire da quelle misure.

## 1. Build, versione, comandi

| Voce | Valore |
|---|---|
| Codice | commit `68796ca970c54bd4fe67ff9bb99160431c4d3b2e`, albero pulito (`git status`: solo la nuova cartella diagnostica) |
| Build | `build/release` (preset `release`). Nessun file di `src/`, `data/rules/` o `data/campaigns/` è più recente di `aeternum_sim.exe` |
| Scenario | `world_1444` (259 Stati con territorio, 300 nazioni), dal 1444-01-01 |
| Seed | 1444 (predefinito) e 7 |

**Comandi.** Le date si calcolano con `--days N` (N = anni × 365 + anni/4):

```
aeternum_sim run --root . --seed 1444 --days N --log        # 30 g, 1, 2, 5, 10, 20, 30, 50, 100 anni
aeternum_sim run --root . --seed 7    --days N --log        # 10 e 50 anni
aeternum_sim run --root . --seed 1444 --days 3652           # ripetizione per il determinismo
aeternum_sim economy --root . --months 600 --out artifacts/economy-long-run/study --label studio-600
aeternum_sim economy --root . --months 600 --tags KOT,VIJ,HAF,OTT,FRA,ING --policy-months 12 \
    --policy-tags VEN --out artifacts/economy-long-run/study --label studio-600-anomali
aeternum_tests --gtest_filter=Integration.*:EconomyBalance.*:… --gtest_output=json:…/integrity_tests.json
ctest --test-dir build/release
```

**Sicurezza.**
- `run` scrive solo sullo standard output: nessun salvataggio, nessun file di dati.
- `economy` scrive solo nella cartella `--out` indicata.
- Non è stato sovrascritto nessun artefatto: per esempio `build/reports/economy/` non è stata toccata.

## 2. Che cosa misurano davvero gli strumenti

| Strumento | Sistemi installati | Che cosa riporta |
|---|---|---|
| `aeternum_sim run` | **tutti**, come nel gioco: economia, valute, merci, rete, mercanti, politica commerciale, crisi, IA economica, eserciti, diplomazia, corti, politica interna, eventi di corte in Lua, eventi documentati | **solo alla fine**: i 5 Stati più ricchi e i 3 più poveri, gli Stati indebitati, in bancarotta e in deficit nell'ultimo mese, la spesa militare dell'ultimo mese, i riepiloghi militari, politici e diplomatici, il checksum. Con `--log`, il registro degli eventi |
| `aeternum_sim economy` | **solo** l'economia di base e l'IA economica: nessuna valuta, merce, mercato, mercante, dazio o crisi | totali mondiali, campione di Stati con i conti per categoria, investimenti, controllo mensile dell'identità contabile («anomalie»); tesori del campione **solo a 12, 36 e 60 mesi**, punti fissi non configurabili |
| Test `Integration.WorldMeasuresAndBalances` | fasi 1–6 complete con il giocatore VEN, **senza eserciti né diplomazia** | 24 mesi: conservazione di merci e denaro ogni mese; importazioni, dazi, compagnie, prestiti, livelli dei prezzi, crisi, tesori in mesi di entrata |

**Limiti di osservabilità** (nessuno strumento li copre):
- **Le azioni dell'IA non sono registrate.** Dazi, compagnie e prestiti tra mercanti sono chiamati con `record=false` (`policy.cpp:324`, `merchants.cpp:634`).
- **Prezzi, quantità, scorte, flussi, capitali dei mercanti, prestiti e dazi** nel lungo periodo non sono visibili da nessun output.
- **Il registro non indica lo Stato soggetto** delle voci di guerra e di battaglia: le guerre non si possono attribuire agli Stati.
- **Salvataggio e caricamento** non si possono fare da `aeternum_sim`.

**Correzione all'audit.** `FULL_GAME_AUDIT.md` §7 diceva «`aeternum_sim run` non misura né verifica i bilanci; il comando `economy` non installa le fasi commerciali».
- La seconda metà è corretta.
- La prima va precisata: `run` **esegue** tutte le fasi, ma non **misura** quasi nulla di esse.

## 3. Indicatori principali

### 3.1 Tesori nella simulazione completa (`run`, seed 1444)

| Data | Stati indebitati | Bancarotte | In deficit (ultimo mese) | Spesa militare mondiale (ultimo mese) | 5° tesoro | 1° tesoro | Tesoro più basso | ms/giorno |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| 1444-01-31 | 0 | 0 | 0 | 0,0 | 136,8 | 268,3 (OTT) | 2,3 | — |
| 1444-12-31 | 0 | 0 | 1 | 65,9 | 209,8 | 338,3 (OTT) | 4,5 | 2,4 |
| 1448-12-31 | 0 | 0 | 0 | 112,1 | 409,1 | 720,7 (TIU) | 13,1 | 4,6 |
| 1453-12-31 | 0 | 0 | 0 | 134,5 | 666,1 | 911,6 (TIU) | 13,6 | 6,2 |
| 1464-01-01 | 0 | 0 | 0 | 168,6 | 1.469,0 | 2.291,8 (HAF) | 26,0 | 8,6 |
| 1473-12-31 | 0 | 0 | 0 | 188,5 | 2.771,1 | 4.568,5 (HAF) | 18,9 | 11,3 |
| 1493-12-31 | 0 | 0 | 0 | 205,4 | 5.544,6 | 9.270,2 (HAF) | 16,0 | 13,2 |
| 1544-01-02 | 0 | 0 | 1 | 208,4 | 12.865,3 | 21.185,3 (HAF) | 16,3 | 14,8 |

**Seed 7, 50 anni:** 1° tesoro 9.171,0 (HAF), 5° 5.532,3 (ING). Gli stessi cinque Stati in testa, con gli stessi indicatori a zero.

### 3.2 Solo economia di base (`economy`, 600 mesi)

| Misura | Valore |
|---|---:|
| Tesoro mondiale 1444 → 1494 | 4.796,8 → **431.210,2** (×90) |
| Sviluppo mondiale | 6177 → 8645 (2468 punti comprati da 185 Stati) |
| Stati con almeno un mese in deficit, indebitati, in bancarotta | **0, 0, 0** |
| Anomalie contabili (identità mensile) | **0** |
| Rientro mediano dell'investimento più economico | 144 mesi (12 anni) |

**Conti mensili all'inizio, per una parte del campione:**

| Stato | Entrate (tasse + produzione) | Uscite | Saldo |
|---|---|---:|---:|
| OTT | 44,7 (29,1 + 15,6) | 18,1 | **+26,7** |
| HAF | 22,8 | 7,1 | **+15,7** |
| VEN | 7,5 | 1,9 | **+5,6** |
| KOT | 3,9 | 1,0 | **+2,9** |

Le uscite sono corte e amministrazione, cioè circa il 25–40% delle entrate.

### 3.3 Fasi commerciali, 24 mesi (test di integrazione)

Misure di `Integration.WorldMeasuresAndBalances` (`integrity_tests.json`):

| Misura | Valore |
|---|---:|
| Entrate statali mondiali | 797 d.c./mese |
| Importazioni (valore base) | 36 d.c./mese (**4,5%** delle entrate) |
| Dazi riscossi in tutto il mondo in 24 mesi | **27,1 d.c.**, lo **0,14%** delle entrate dello stesso periodo |
| Stati con dazi | 94 su 258 |
| Compagnie fondate | 3 |
| Contratti | 20 |
| Prestiti tra operatori | **0** (acquisti non finanziati: 0) |
| Valute con livello dei prezzi diverso da 1000 | **0** (minimo e massimo 1000) |
| Credibilità minima | 700 |
| Crisi | 10 (7 commerciali, 3 di approvvigionamento) |
| Stati IA con tesoro < 6 mesi di entrate | **0 su 258** |
| ≥ 12 mesi / ≥ 24 mesi / ≥ 36 mesi | 258 / 95 / 8 |

Ogni mese i test controllano la conservazione delle merci e del denaro scambiato, e risultano superati.

### 3.4 Crisi su 100 anni (registro di `run`, seed 1444)

| Decennio | Commerciali | Approvvigionamento |
|---|---:|---:|
| 1440 | 36 | 16 |
| 1450 | **203** | 44 |
| 1460 | 70 | 29 |
| 1470 | 30 | 29 |
| 1480 | 34 | 32 |
| 1490 | 16 | 26 |
| 1500 | 93 | 14 |
| 1510 | **121** | 28 |
| 1520 | 47 | 18 |
| 1530 | 59 | 11 |
| 1540 (2 giorni) | 34 | 9 |
| **Totale** | **743** | **256** |

- **Crisi finanziarie e monetarie in 100 anni: 0.**
- **Mese delle crisi commerciali:** gennaio 211, febbraio 227, marzo 187; da aprile a dicembre tra 8 e 19 al mese. Quindi **l'84% cade nel primo trimestre**.
- **Profondità:** in 209 casi il commercio con gli altri mercati scende allo **0%** della media dell'anno.
- **Cause indicate:** «nuovi dazi» 927 volte, «guerra» 150.
- **Approvvigionamento:** solo cereali, concentrate nel nord-est europeo e in Siberia/Mongolia. Gli Stati più colpiti in 100 anni sono l'Ordine livoniano (31 crisi), gli Yuan settentrionali (27), Novgorod (26), Tjumen' (26), Dorpat (20) e Ösel-Wiek (19).

### 3.5 Altri sistemi (100 anni, seed 1444)

- **Guerre:** 132 dichiarate, 144 paci, 601 battaglie, 100 armate distrutte.
- **Corti:** 919 successioni.
- **Politica interna:** 1923 crisi di governo, 9 rivolte, 6 cambi di regime.
- **Province:** a fine periodo 16 sono occupate, e nessuna ha cambiato proprietario per conquista (dedotto: le paci non trasferiscono province).
- **Crescita dello stato:** da 7466 a 20796 personaggi e da 7323 a 20454 persone politiche; il registro arriva a 24.440 voci.

## 4. Risposte alle domande

1. **La tesoreria cresce senza limite?**
   **Sì, ed è osservato.** Il 1° tesoro passa da 338 d.c. (1444) a 9.270 (1493) e a 21.185 (1544).
   - Nello studio di base il tesoro mondiale cresce di 90 volte in 50 anni, e nessuno Stato ha mai un mese in deficit.
   - Il motivo: le entrate superano le uscite fisse del 60–75% (§3.2), e l'unico impiego è l'investimento in sviluppo, che si ripaga in 12 anni e ad ogni acquisto produce un'entrata in più.
   - La spesa militare mondiale si ferma a circa 208 d.c. al mese, circa il 25% delle entrate di inizio partita: dedotto, perché le entrate dei decenni successivi non sono misurate.
   - Riguarda tutti gli Stati con territorio: anche i più poveri passano da 2,3 a circa 16–37 d.c.

2. **Le entrate vengono dall'economia reale?**
   **Quasi solo da regole fiscali.** Tasse e produzione sono funzioni dello sviluppo (`tax_per_development`, `production_per_development`).
   - Le merci prodotte non pagano lo Stato: valgono circa 9,4 volte quello che lo Stato preleva (`ScaleOfGoodsAgainstTheTreasury`: 1.175.000 contro 125.000 micro-d.c. per punto), ma restano nei mercati.
   - Il commercio entra nel tesoro solo con i dazi.

3. **Quanto pesa il commercio?**
   **È marginale.** I dazi valgono lo 0,14% delle entrate e le importazioni il 4,5% del loro valore (24 mesi).
   - Oltre i 24 mesi non è misurabile.
   - L'eccezione possibile è Kotte (punto 9).

4. **I prezzi reagiscono agli squilibri?**
   **Non verificato oltre i 24 mesi.**
   - Nei 24 mesi misurati il livello dei prezzi di **nessuna** valuta si è mosso.
   - In 100 anni non c'è nessuna crisi monetaria. Dedotto: il livello dei prezzi resta vicino a 1000, perché si muove con la credibilità, che cala con debiti e deficit, cioè proprio ciò che non accade.
   - I prezzi relativi per bene e mercato non sono osservabili da nessun output.

5. **L'IA usa il credito?**
   **No.** In 24 mesi: 0 prestiti tra operatori e 0 acquisti non finanziati. In 100 anni: 0 crisi finanziarie e 0 Stati indebitati.
   - **Collo di bottiglia, dedotto:** il capitale non manca mai a nessuno, perché ogni Stato ha almeno 6 mesi di entrate in cassa. Il credito parte solo dove c'è un bisogno reale, come prevede il test `CreditWhenThereIsARealNeed`, e quel bisogno non nasce.

6. **Le compagnie sono sostenibili?**
   **Non verificabile nel lungo periodo:** il capitale, i profitti e i fallimenti dei mercanti non compaiono in nessun output.
   - In 24 mesi le compagnie sono 3 e i capitali non diventano mai negativi (lo controlla il test).

7. **Le carenze sono transitorie o persistenti?**
   **Persistenti in aree precise.** In 100 anni ci sono 256 crisi, tutte di cereali, nelle stesse zone fredde: Livonia, Novgorod, Pskov, Tver', Siberia, Mongolia. L'Ordine livoniano ne ha 31.
   - Ogni crisi si chiude (il test `SupplyCrisisComesAndGoesWithoutDoublePenalty` lo verifica), ma poi si ripresenta.
   - La causa **non è stata verificata** perché le quantità non sono osservabili. L'ipotesi più probabile è la **scarsità fisica**, per la bassa produzione di cereali nei climi freddi, combinata con mercati di grandi celle e scambi tra mercati piccoli in valore.
   - Il denaro insufficiente è escluso: nessuno di questi Stati è in deficit o indebitato.

8. **I dazi danno incentivi coerenti?**
   **No: è il segnale più forte raccolto.**
   - L'84% delle crisi commerciali cade tra gennaio e marzo, subito dopo la revisione annuale dei dazi dell'IA (solo a gennaio, `policy.cpp`).
   - La causa è «nuovi dazi» in 927 menzioni.
   - In 209 casi il commercio tra mercati si azzera.
   - **Dedotto:** il dazio protettivo dell'IA, che scatta se le importazioni annue superano 1,5 volte le esportazioni, supera il margine dei mercanti e blocca del tutto i flussi invece di ridurli.
   - L'attribuzione delle cause va controllata: per esempio, il crollo della Castiglia nel 1445 cita i nuovi dazi di Adal e Ajuran, nel Corno d'Africa. Non è dimostrato che sia sbagliata, perché le rotte possono attraversare quei mercati.

9. **Gli squilibri si amplificano o convergono?**
   **Si amplificano, senza convergere.**
   - **Crescita dei tesori:** il 1° tesoro raddoppia ogni 10–20 anni (2.292 → 4.569 → 9.270 → 21.185) e non si stabilizza.
   - **Le crisi commerciali tornano a ondate:** 203 negli anni 1450 e 121 nei 1510.
   - **I costi della simulazione crescono:** da 2,4 a 14,8 ms per giorno simulato, perché personaggi e registro crescono senza limite.
   - **Anomalia non spiegata:** Kotte (KOT, 8 province) è 2° a 50 e a 100 anni, con 6.955 e 19.216 d.c. Con la sola economia di base il suo saldo iniziale è di 2,9 d.c. al mese, e in 600 mesi un saldo di quell'ordine non arriva a 6.955. Dedotto: c'è una fonte di entrata delle fasi complete (dazi, dividendi o assenza di guerre) che lo strumento non permette di attribuire. Lo stesso vale per Vijayanagara (4 province, 4° a 20 anni e 5° a 30).

10. **I risultati sono riproducibili?**
    **Sì, è osservato.**
    - Due esecuzioni da 10 anni con il seed 1444 danno lo stesso checksum: `278c8c2964c96ce2`.
    - Le esecuzioni da 365 giorni e da 1 anno, lanciate separatamente, danno lo stesso checksum: `d4efe840c741fa0d`.
    - Con il seed 7 i risultati sono diversi nei dettagli ma con la stessa struttura: stessi 5 Stati in testa e tesori entro il 3%. Gli squilibri sono quindi **strutturali**, non legati al seed.

## 5. Test di integrità

| Proprietà | Strumento | Esito | Limite |
|---|---|---|---|
| Il denaro non si crea e non si distrugge | `Integration.WorldMeasuresAndBalances`, `Goods.MarketsCreateNoMoney`, `Trade.WorldPaymentsBalance`, `Goods.TradeMovesGoodsAndMoneyWithoutCreatingEither` | superati | solo 24 mesi, senza guerra; oltre, nessuno strumento |
| Le merci non compaiono e non spariscono | stessi test (identità per provincia, importato uguale a esportato) | superati | 24 mesi |
| Entrate e spese contate una volta | `economy` (0 anomalie in 600 mesi, identità mensile), `Merchants.NothingIsCountedTwice`, `EconomyBalance.LoansAreProportionalAndInterestIsChargedOnce` | superati | `economy` copre solo l'economia di base |
| Salvataggio e caricamento non alterano il risultato | `Save.RoundTripRestoresTheWholeDynamicState`, `Integration.DeterminismAndSavesWithCrises`, `Merchants.SaveLoadMigrationAndReproducibility` | superati | orizzonti brevi; `aeternum_sim` non può salvare né caricare, quindi non verificato su 50–100 anni |
| L'ordine dei sistemi è coerente | `Integration.MonthlyOrderOfTheSystems` (economy, markets, finance, trade_policy, crises, ai_economy, currencies) | superato | — |
| Nessun NaN, infinito o overflow | — | **non verificato direttamente**. Nessun valore assurdo negli output (tesori positivi e crescenti in modo regolare); `Money` è un intero a 64 bit con aritmetica saturante | i valori interni dei mercati non sono visibili |
| Nessuno Stato esce dalla simulazione | `run` | 259 Stati con territorio dall'inizio alla fine | nessuna conquista di province (§3.5) |

Test eseguiti in questa fase:
- **30 test d'integrità selezionati:** superati 30 su 30 (`integrity_tests.json`);
- **suite completa `ctest --test-dir build/release`:** superati 628 su 628.

## 6. Anomalie: classificazione

### Bug dimostrati
- **Nessuno nell'economia.** Tutti i controlli contabili esistenti sono superati.

### Bug probabile, fuori dall'economia
- **Il limite di istruzioni Lua degli eventi di corte si accumula tra una chiamata e l'altra.**
  - Il commento in `court_events.cpp:20` dice «per call», ma `lua_sethook(..., LUA_MASKCOUNT, 200000)` viene impostato una sola volta (riga 86), e il contatore di Lua conta le istruzioni di tutte le chiamate.
  - Errori «troppe istruzioni» per esecuzione: 0 in 1 anno, 2 in 10, 12 in 50, 22 in 100, e 12 anche con il seed 7 a 50 anni. Il primo compare il 1447-10-01, nell'evento `ambasceria_cortese` (SHI).
  - Colpiscono condizioni di una riga (`court.lua:19`, `:30`), che da sole non possono eseguire 200.000 istruzioni.
  - Effetto: alcuni eventi di corte vengono saltati a caso, ma in modo deterministico.
  - Va confermato con un test mirato prima di correggerlo.

### Squilibri di bilanciamento (dimostrati dai dati)
1. **Accumulo illimitato dei tesori:** nessun deficit, nessun debito, nessuna bancarotta in 100 anni (§3.1, §3.2).
2. **I dazi protettivi dell'IA azzerano i flussi:** l'84% delle crisi commerciali avviene dopo la revisione di gennaio (§3.4).
3. **Il credito e la moneta sono inerti:** 0 prestiti, 0 movimenti del livello dei prezzi, 0 crisi finanziarie e monetarie (§3.3, §3.4).
4. **Carenze di cereali ricorrenti** nelle stesse regioni (§3.4).
5. **Il commercio pesa poco nelle entrate:** 0,14% dai dazi (§3.3).

### Limiti di osservabilità
- Prezzi, quantità, capitali, prestiti e dazi oltre i 24 mesi.
- Azioni dell'IA non registrate.
- Stato soggetto delle guerre assente dal registro.
- Tesori dello studio solo a 12, 36 e 60 mesi.
- Nessun salvataggio da `aeternum_sim`.
- Tesoro mondiale, mediana e distribuzione completa nella simulazione completa: `run` stampa solo 8 righe.

### Non riproducibile o non verificato
- La causa dell'anomalia di Kotte e Vijayanagara.
- La causa fisica o di trasporto delle carenze.
- La correttezza dell'attribuzione delle cause commerciali a Stati lontani.
- Il comportamento delle compagnie oltre i 24 mesi.

### Altro (non economico, osservato)
- In 100 anni nessuna provincia cambia proprietario, pur con 132 guerre e 144 paci: coerente con l'audit (niente assedi, solo paci bianche).
- Il costo della simulazione cresce di 6 volte in 100 anni (§3.1).

## 7. Le tre correzioni economiche più importanti

**1. Spese ricorrenti e impieghi del denaro (P0.3).**
- **Problema:** tesori ×90 in 50 anni nello studio di base, nessun deficit in 100 anni, l'unico impiego si ripaga in 12 anni.
- **Prove:** §3.1, §3.2, `studio-600.md`.
- **Conseguenza:** finché il denaro non ha usi ricorrenti (mantenimento in pace, guarnigioni, fortificazioni, corte che cresce con lo Stato), credito, moneta, crisi finanziarie e pressione fiscale non entrano mai in gioco.

**2. Regola dei dazi protettivi dell'IA.**
- **Problema:** l'84% delle 743 crisi commerciali tra gennaio e marzo, 209 crolli allo 0%, «nuovi dazi» come causa 927 volte.
- **Prove:** §3.4 e `run_s1444_y100.log`.
- **Correzioni da valutare:**
  - un dazio graduale e limitato dal margine dei mercanti;
  - un'isteresi, per non alzare e abbassare il dazio ogni anno;
  - un controllo dell'effetto dopo l'introduzione.
- **Da fare prima:** registrare le decisioni dell'IA, punto 3.

**3. Osservabilità di lungo periodo (`aeternum_sim run --report`).**
- **Problema:** senza misure annuali di prezzi, flussi, dazi, capitali, prestiti, distribuzione dei tesori e azioni dell'IA, le correzioni 1 e 2 non si possono verificare, e Kotte, le carenze e le compagnie non si possono spiegare.
- **Prove:** §2 e §6.
- **Perché è terza:** non cambia il gioco, ma è il prerequisito per misurare le prime due. Il piano esiste già in `docs/reports/economy/piano-collaudo-lungo-periodo.md`.

Fuori dall'economia, prima di P0.3 conviene confermare il bug del limite di istruzioni Lua: la correzione è piccola e circoscritta.

## 8. File di questa fase

**Creato:** `docs/audit/ECONOMY_LONG_RUN_REPORT.md`, questo rapporto.

**In `artifacts/economy-long-run/`**, non versionati, nuovi, nessun artefatto esistente sovrascritto:
- `run_s1444_d30.log`, `run_s1444_d365.log`, `run_s1444_y{1,2,5,10,20,30,50,100}.log`, `run_s1444_y10_repeat.log`, `run_s7_y{10,50}.log`;
- `study/studio-600.{md,json}`, `study/studio-600-anomali.{md,json}`, `study_600.log`, `study_600_anomali.log`;
- `integrity_tests.{json,log}`, `ctest_release.log`.

Nessuna modifica al codice, ai dati o ai test, nessun commit, nessun push.
