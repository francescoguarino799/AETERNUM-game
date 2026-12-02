# Simulation Lab: rapporto della fase 1.4

Fase eseguita il 6 novembre 2026. La fase 1.5 non è iniziata.

## Sintesi

**Il laboratorio ora registra molto di più di ciò che il motore sa già, senza cambiarne il comportamento:**
- debito per Stato in ducati;
- prezzi per mercato;
- scorte;
- fatica e rifornimento degli eserciti;
- un registro delle guerre con obiettivo, esito e clausole;
- assedi classificati;
- regni con il motivo della fine;
- alleanze come intervalli;
- superfici in km²;
- una scheda storica per ogni Stato.

**Il motore non cambia:**
- stesso seed, stessi 20 anni: checksum identico con il binario 1.3 e con l'1.4 (`48e57b7b3d9c32ca`);
- 50 anni del seed 1444: checksum al 1493 identico a quello della campagna completa (`c73c11f0d7e56dce`);
- costo misurato: nullo entro il rumore, 76,9 s contro 76,9 s.

**Le corse delle fasi precedenti restano leggibili.** Per le nuove metriche dicono «non registrato nella corsa», mai zero.

**Cosa il motore non permette, e perciò resta assente:**
- importo originario, rimborsi e scadenze dei prestiti bancari;
- scorte di Stato e dei mercati, che non esistono nel modello;
- giorni di autonomia degli eserciti;
- perdite degli assedianti;
- motivo della fine di un'alleanza;
- parti dei patti diversi dalla pace;
- demografia.

### Tipi di dato

| Tipo | Significato |
|---|---|
| Simulato | Letto dallo stato della partita dal registro (`src/sim/world_activity.cpp`) |
| Derivato | Calcolato in `tools/simulation_lab/report14.js`, con la formula nel catalogo |
| Ricostruito | Proprietari, relazioni e alleanze, dallo scenario e dagli eventi |
| Statico | Superfici delle province, dalle geometrie |
| Non disponibile | Dichiarato come tale |

---

## 1. Baseline del repository

| Voce | Atteso dalla consegna 1.3 | Misurato all'inizio della fase |
|---|---|---|
| Commit | `68796ca` | `68796ca` |
| Voci Git | 258: 83 modificate, 175 non tracciate | 258: 83, 175; 0 in stage |
| Formato di salvataggio | 26 | 26 |
| Test CI | 1274 superati, 1 saltato | Confermato |
| Test Release | 1274 superati, 1 saltato | Confermato |
| Schemi | `aeternum-activity/2`, `aeternum-report/1` | Confermati in `lab.cpp` e `report.js` |

**Documenti e sorgenti letti:** i rapporti 1.2 e 1.3, gli strumenti in `tools/simulation_lab/`, `src/sim/world_activity.*`, e le strutture di economia, militare, diplomazia e corti in `src/sim/simulation.hpp` e `src/sim/war_state.hpp`.

---

## 2. Catalogo delle metriche

**File:** `tools/simulation_lab/configs/metrics_catalog.json`, schema `aeternum-metrics/1`.

**Contenuto:** 44 metriche. Ognuna ha id stabile, nome, categoria, fonte nel codice, unità interna ed esportata, conversione, tipo, frequenza, disponibilità, aggregazione e affidabilità.

| Tipo | Esempi |
|---|---|
| Stock | `eco.treasury`, `eco.debt`, `eco.stock_provinces`, `mil.men`, `ter.area_owned` |
| Flusso | `eco.income_period`, `eco.goods_flows`, `mil.losses`, `mil.supply_sources` |
| Evento | `eco.bankruptcy`, `mil.war`, `mil.siege`, `pol.reign`, `pol.alliance`, `ter.owner_change` |
| Stato | `eco.price_real`, `eco.price_nominal`, `mil.fatigue`, `mil.supply`, `pol.court_state` |
| Derivato | `eco.debt_to_income`, `eco.treasury_in_months`, `eco.military_to_income`, `eco.states_in_difficulty` |

| Disponibilità | Metriche |
|---|---:|
| Verificata | 37 |
| Parziale | 3: `pol.treaty_other`, `ter.area_controlled`, `ter.capital_change` |
| Assente | 4: `eco.stock_state`, `eco.stock_market`, `mil.autonomy_days`, `dem.population` |

**Regole verificate da un test** (`test_report.js`):
- nessun id ripetuto;
- ogni metrica ha unità, tipo e fonte;
- stock e flussi non vengono mai sommati tra loro.

---

## 3. Schema dei dati

**Corsa: `aeternum-activity/3`**, scritto nella prima riga di `activity.jsonl`.

**File nuovi:**

| File | Frequenza | Contenuto |
|---|---|---|
| `markets.jsonl` | Inizio e ogni dieci anni | Per mercato e merce: prezzo reale, prezzo nominale, offerta, domanda, scambiato, importato, esportato |
| `armies.jsonl` | Inizio e ogni dieci anni | Un esercito per riga |
| `wars.jsonl` | A ogni fine di guerra, e quelle aperte a fine corsa | Una guerra per riga |
| `sieges.jsonl` | A ogni fine di assedio, e quelli aperti | Un assedio per riga |
| `reigns.jsonl` | A ogni fine di regno, e quelli in corso | Un regno per riga |

**Campi aggiunti a file esistenti:**

| File | Campi nuovi |
|---|---|
| `states.jsonl` | `debt_dc`, `interest_dc_month`, `credit_until`, `finance_*`, `stocks`, `army_provisions`, `held_not_owned`, `ruler`, `ruler_name`, `dynasty`, `heir`, `regency`, `ruler_captive`, `contest` |
| `activity.jsonl` | `logistics`, con fatica e rifornimento ponderati per uomini e la provenienza del grano; in `goods`, tutti i flussi delle merci; in `world`, `debt_dc` |

**Report: `aeternum-report/2`.** Le misure della 1.4 stanno nel campo `deep`. Un lettore di `report/1` le ignora.

**Compatibilità:** le corse con schema 1 o 2 si leggono come prima. Le metriche che non hanno valgono `non registrato nella corsa`, mai 0. Nessun archivio è stato riscritto.

### Unità

| Grandezza | Unità del motore | Unità esportata | Conversione |
|---|---|---|---|
| Denaro | Millesimi della valuta nazionale | d.c. | `treasury_account`, `to_account`, `convert`, poi /1000 |
| Prezzi | Milionesimi di d.c. per unità del motore | d.c. per unità | /10⁶ |
| Merci | Millesimi di unità del motore | Unità del motore | /1000 |
| Fatica | Millesimi di punto, 0–100.000 | Punti su 100 | /1000 |
| Rifornimento | Millesimi | % | /10 |
| Superficie | Calcolata | km² | Statica |

**Le unità delle merci non sono unità fisiche verificate.** Le «tonnellate» di cereali del motore non sono tonnellate (E4.5.2), e nessun report le converte.

---

## 4. Modello statistico economico

| Misura | Fonte | Tipo |
|---|---|---|
| Debito bancario residuo | `CountryEconomy::loans`, convertito con `to_account` | Stock, d.c. |
| Interessi dell'ultimo mese | `Ledger::interest` | Flusso |
| Prestiti tra le parti | `GameState::finance_loans`, solo attivi, con lo Stato come debitore o creditore; convertiti con `convert` | Stock e interessi pagati |
| Debito / entrate annue | `debt_dc / (income_dc × 12)` sugli Stati indebitati con entrate | Derivato, mediana |
| Interessi / entrate | Somma degli interessi / somma delle entrate dell'ultimo mese | Derivato |
| Spesa militare / entrate | Sul periodo | Derivato |
| Variazione di entrate, uscite e tesori | Rispetto alla rilevazione precedente | Derivato |
| Stati in difficoltà | Disavanzo nell'ultimo mese, con debito, falliti almeno una volta | Tre conteggi separati, mai sommati |
| Prezzi | `MarketGood::price_micro`, reale e comparabile; `nominal_price`, applicato e in valuta | Media, mediana, minimo, massimo, coefficiente di variazione tra mercati, solo sul prezzo reale |
| Scorte | `GoodFlow::stock` delle province di ogni Stato | Stock |
| Provviste degli eserciti | `ArmyCampaign::provisions` | Stock |
| Flussi delle merci | Prodotto, consumato, mancato, domanda, venduto, comprato, importato, esportato, deperito, requisito, foraggiato | Flusso annuale |

**Il debito è il capitale residuo, non il numero dei prestiti.** Test: `Phase14Economy.DebtIsThePrincipalLeftInDucatsNotTheNumberOfLoans`.

**Esempio reale**, seed 1444 al 1474 (`reports/stats14b_1444-…/decennial/1474-01-01.md`):

```
| Debito bancario residuo, tutti gli Stati | 0 d.c. |
| Spesa militare / entrate             | 16,1% |
| Variazione dei tesori                | 63,0% |

| Merce | Mercati | Media  | Mediana | Min    | Max    | Coeff. di variazione |
| grain | 126     | 0,0371 | 0,0290  | 0,0290 | 0,0800 | 0,408 |
| silk  | 126     | 21,78  | 24,00   | 3,00   | 24,00  | 0,232 |
```

**Le criticità della 1.2 restano visibili e immutate:**
- nessuno Stato ha debito nel 1444–1494;
- i tesori crescono del 63% in un decennio;
- il tesoro mediano in mesi di entrate è nella tabella delle criticità di ogni report.

---

## 5. Modello statistico militare

| Misura | Fonte | Note |
|---|---|---|
| Fatica per esercito | `Army::fatigue` (livello, giorni di marcia e di riposo), `order.pace` | `armies.jsonl`, ogni dieci anni |
| Fatica nel periodo | Alla chiusura di ogni mese: somma di uomini × fatica / somma degli uomini | Media **ponderata per uomini**; massima; quote di uomini oltre 25, 50, 75 punti |
| Guerra | `WarStats`, osservata ogni giorno dal laboratorio, e `WarRecord`, conservato fino alla fine | Attaccante, difensore, conflitto, obiettivo, province dell'obiettivo, Stato per cui si combatte, legame sospeso, battaglie vinte e perdite per parte |
| Esito | `describe_treaty` | `capitulation`, `decisive`, `negotiated`, `status_quo`, `exhaustion`, `coalition`, `idle`, `other` |
| Vincitore e obiettivo raggiunto | `describe_treaty` | **Due colonne diverse:** esito militare e successo diplomatico |
| Clausole | `describe_treaty` | `tipo:provincia:Stato` |
| Assedio | `GameState::occupations` fortificate, seguite ogni giorno | Inizio, fine, durata, guarnigione iniziale e piena (`garrison_of`, `full_garrison_of`), perdite della guarnigione, giorni di blocco, giorni con battaglia sul posto |

**La media ponderata non è quella semplice.** Nel test sintetico, con eserciti di 1000 e 3000 uomini a 10 e 60 punti, la ponderata vale 47,5 e la semplice 35. I report danno entrambe, con nome diverso.

**Una guerra aperta ha solo la durata maturata:** nessuna fine viene inventata. Test: `Phase14Military.AWarHasItsGoalItsOutcomeItsClausesOrOnlyItsAccruedTime`.

### Esito di un assedio

| Esito | Quando |
|---|---|
| `won` | La provincia è in mano all'assediante |
| `ended_by_peace` | I due Stati non sono più in guerra |
| `broken_by_relief` | Negli ultimi dieci giorni dell'assedio c'è stata una battaglia sul posto |
| `abandoned` | In tutti gli altri casi |

`abandoned` **non** è una sconfitta.

### Seed 1444, 1444–1494, dai file della corsa

| Ambito | Risultato |
|---|---|
| Guerre | 74 in tutto, 73 concluse |
| Esiti | Capitolazione 44, negoziata 12, inattività 6, decisiva 5, coalizione 5, esaurimento 1 |
| Obiettivo raggiunto | 19 guerre |
| Clausole | Riparazioni 55, cessioni 43, status quo 12, vassallaggi 9, riscatti 7, liberazioni 1 |
| Assedi | 24: vinti 19, abbandonati 3, spezzati da un soccorso 2 |

---

## 6. Modello statistico logistico

| Misura | Fonte |
|---|---|
| Rifornimento per esercito | `Army::supply_permille`, alla chiusura del mese |
| Rifornimento nel periodo | Media ponderata per uomini; mesi-esercito a corto e senza alcun rifornimento; in marcia forzata; nei quartieri |
| Provenienza del grano | `GameState::supply_diagnostics`, scritte quel giorno da `requisition_and_supply` in `military.cpp`: chiesto, trovato sul posto, dal mercato, dalle provviste, mancato |
| Eserciti che foraggiano | `armies_foraging` |

**Giorni di autonomia: non calcolati.** Il consumo di un esercito dipende dal luogo e dalla stagione, e il motore non lo registra per esercito. Ricavarlo dalla razione standard sarebbe una stima non verificata.

**Esempio reale**, seed 1444, 1464–1473:

| Misura | Valore |
|---|---|
| Fatica media ponderata | 0,8 punti su 100 |
| Fatica massima | 98,1 punti |
| Uomini oltre 50 punti | 0,7% |
| Rifornimento medio ponderato | 96,2% |
| Mesi-esercito a corto | 1,6% |
| Mesi-esercito nei quartieri | 116 |

---

## 7. Modello politico e dinastico

| Misura | Fonte |
|---|---|
| Regno | `Court::ruler` seguito ogni giorno, perché un regno di poche settimane non va perso: sovrano, nome, dinastia, nascita (con il flag `birth_estimated` del motore), inizio, fine, età |
| Come finisce un regno | `death` se `Character::death` è registrata; `abdication`, `captivity`, `deposed`, `union` da `former_rulers`; `vacant` senza successore; altrimenti `replaced` |
| Successione | Successore, se era l'erede del giorno prima, se era il pretendente di una contesa |
| Corte alla data | Erede, reggenza (`CrownState`), sovrano prigioniero (`prisoners`), contesa con pretendente, sostenitore e guerra civile (`contests`) |
| Alleanze | Intervalli dallo scenario e dagli eventi `bond_new` e `bond_ended`: inizio, fine, durata, età mediana di quelle in vigore |
| Trattati di pace | Clausole dal registro delle guerre |
| Altri trattati | Solo il numero per anno e tipo |
| Struttura degli Stati | Come nella fase 1.3: indipendenti, subordinati per tipo, minori in unione personale, sempre separati |

**Un regno iniziato prima della corsa non ha una data d'inizio inventata.** Un cambio di sovrano non è una morte. Test: `Phase14Politics.AReignEndsByDeathByAbdicationOrByAnotherRulerAndSaysWhich`.

### Seed 1444, 1444–1494

| Ambito | Risultato |
|---|---|
| Regni | 630 righe: finiti per morte 454, abdicazione 2, sostituzione 1, trono vacante 1; ancora in corso 172 |
| Successori | L'erede in 262 casi |
| Durata mediana dei regni con inizio noto, 1464–1473 | 10 anni |
| Età mediana alla fine, 1464–1473 | 55,3 anni |

**Criticità della 1.2, misurate:**
- alleanze in vigore 30 al 1474, con età mediana 28,6 anni;
- 0 alleanze finite in 50 anni e 3 seed;
- annessioni mai osservate.

---

## 8. Modello territoriale

| Misura | Metodo |
|---|---|
| Superficie posseduta per Stato | Proprietari ricostruiti × superficie delle province. Vale anche per le corse della 1.2 |
| Superficie controllata | Posseduta − province proprie tenute da altri + province tenute ma non possedute (`held_not_owned`). Solo per le corse della 1.4 |
| Classifiche | Separate, per superficie, province, sviluppo, uomini, tesoro, entrate. Nessun indice di potenza. «Popolazione: non simulata» |

**Possesso e controllo sono diversi.** Esempio reale, seed 1444 al 1474: Yuan settentrionali, 1.181.401 km² posseduti e 896.428 controllati. Test: `Phase14Territory.AProvinceHeldButNotOwnedIsListedWithItsHolder`, e in JavaScript con superficie posseduta 120 e controllata 0 per lo stesso Stato.

---

## 9. Calcolo delle superfici

**Strumento:** `tools/simulation_lab/province_area.js` scrive `tools/simulation_lab/derived/province_area.json`, schema `aeternum-province-area/1`, con gli hash delle geometrie usate.

**Metodo:**
- **Coordinate:** longitudine e latitudine geografiche in gradi, l'unico riferimento di GeoJSON. Le geometrie non dichiarano un `crs`.
- **Superficie:** sulla sfera autalica di WGS84, raggio 6371,0072 km, la sfera con la stessa superficie dell'ellissoide. Integrale esatto di sin(latitudine) lungo lati rettilinei in longitudine e latitudine, come li disegna la mappa.
- **Prima verifica, indipendente:** formula di Gauss nella proiezione cilindrica equivalente di Lambert.
- **Seconda verifica:** l'`area_km2` del dataset, calcolata dal motore in `src/geo/geometry.cpp` sulla sfera di raggio medio 6371,0088 km.
- **Geometrie:** buchi sottratti, multipoligoni sommati parte per parte. Segnalati anelli corti, non chiusi, attraverso l'antimeridiano, e geometrie mancanti.

### Risultati

| Controllo | Valore |
|---|---|
| Province | 2934, tutte con geometria |
| Multiparte | 627 |
| Con buchi | 37 |
| Anelli difettosi | 0 |
| Lati attraverso l'antimeridiano | 0: le geometrie sono già tagliate |
| Superficie totale | 146.735.704 km² |
| Scarto relativo dal dataset | Mediana 0,0003%, 99° percentile 0,03%, massimo 0,56% |
| Scarto relativo da Lambert | 99° percentile 0,011%, massimo 0,09% |

**Limiti:**
- Le sovrapposizioni tra province non sono verificate qui: le controlla il validatore topologico del progetto (`aeternum_provinces validate`, fase 2.3).
- Il Vaticano, con 0,4 km², arrotonda a 0.
- Una sfera non è l'ellissoide. Lo scarto di superficie tra la sfera autalica e WGS84 per province piccole è sotto lo 0,5%: stima, non misurata qui.

**Test:** `surfaces: a square degree at the equator, an island, a hole, a multipolygon, and no geometry`.
- Un grado quadrato all'equatore vale 12.364 km², non 1.
- A 60° di latitudine vale circa la metà.

---

## 10. Metriche disponibili e mancanti

| Area | Disponibili | Mancanti, perché il motore non le ha |
|---|---|---|
| Economia | Debito residuo, interessi, prestiti tra le parti, prezzi reali e nominali per mercato, scorte provinciali per Stato, flussi completi delle merci, indicatori derivati | Importo originario, rimborsi e scadenze dei prestiti bancari; scorte di Stato e dei mercati |
| Militare | Fatica per esercito e ponderata; rifornimento e provenienza del grano; guerre con obiettivo, esito, vincitore, clausole, battaglie, perdite; assedi classificati | Giorni di autonomia; perdite degli assedianti |
| Politica | Regni con fine, successore, erede, pretendente, età; reggenze, prigionie, contese; alleanze con durata; clausole di pace | Motivo della fine di un'alleanza; parti di patti, matrimoni e accordi commerciali; nomi delle dinastie generate, spesso vuoti |
| Territorio | Superficie posseduta (tutte le corse), controllata (dalla 1.4), province, cambi di proprietario e di capitale | Frontiere come linee |
| Demografia | Nulla | Tutto: **Demografia: non simulata.** HYDE resta una stima statica non usata |

**Metriche che richiederebbero modifiche future al motore:**
- registro dei rimborsi dei prestiti bancari;
- consumo per esercito;
- perdite per lato negli assedi;
- motivo della fine delle alleanze;
- parti dei trattati non di pace.

---

## 11. Aggiornamento del report generator

**Nuovo modulo:** `report14.js`, richiamato da `report.js`. Contiene caricamento, calcoli, sezioni, tabelle, schede nazionali e misure di confronto.

**Ogni report ha una sezione 11, «Statistiche approfondite (fase 1.4)»**, con le sottosezioni:
- debito e indicatori economici;
- prezzi e scorte;
- fatica e rifornimento;
- registro delle guerre e degli assedi;
- sovrani, dinastie e alleanze;
- superficie.

Ogni sottosezione apre con la disponibilità di ciascuna metrica nella corsa.

**Nella sezione 10:** le frasi «non registrato» compaiono ora solo quando la corsa non ha davvero quel dato.

**Schede nazionali:** `countries/<sigla>.md`, una per ogni Stato mai apparso, compresi quelli scomparsi, segnati «assente» nelle date in cui non ci sono. Per esempio, `countries/VEN.md` nel seed 1444:

```
| Data       | Province | Superficie, km² | Sviluppo | Uomini | Tesoro, d.c. | Entrate/mese | Debito | Regime              | Sovrano |
| 1444-01-01 | 14       | 76.361          | 56       | 1000   | 37           | 0,0          | 0      | oligarchic_republic | Francesco Foscari |
| 1494-01-01 | 14       | 76.361          | 71       | 1000   | 2317         | 8,1          | 0      | oligarchic_republic | Bernabò di Roccalta |
```

**Confronti tra seed:** 13 misure nuove.
- La colonna «Corse con il dato» dice in quante corse esiste. Una corsa senza il dato è esclusa, mai contata come zero.
- Quote e prezzi hanno l'unità nel nome.

---

## 12. Nuove tabelle

In `reports/<experiment_id>/tables/`:

| Tabella | Contenuto | Righe, seed 1444, 50 anni |
|---|---|---:|
| `debt.csv` | Debito, prestiti, interessi, prestiti tra le parti per Stato e data | 1554 |
| `prices.csv` | Prezzo reale e nominale, offerta, domanda, scambi per mercato, merce e data | 8316 |
| `stocks.csv` | Scorte per Stato, merce e data | 10.960 |
| `fatigue.csv` | Ogni esercito alle date: fatica, marcia, riposo, rifornimento | 546 |
| `supply.csv` | Per anno: rifornimento e fatica ponderati, provenienza del grano | 50 |
| `war_history.csv` | Ogni guerra: obiettivo, vincitore militare, obiettivo raggiunto, esito, clausole, battaglie, perdite | 74 |
| `sieges.csv` | Ogni assedio con esito e guarnigione | 24 |
| `rulers.csv` | Ogni regno | 630 |
| `dynasties.csv` | Corte di ogni Stato alle date | 1554 |
| `alliances.csv` | Ogni alleanza come intervallo | 35 |
| `treaties.csv` | Paci con clausole; altri trattati per anno, solo il numero | 138 |
| `territorial_area.csv` | Superficie posseduta e controllata per Stato e data | 1554 |
| `country_history.csv` | Tutto lo Stato, data per data | 1567 |

**Restano anche le tabelle della 1.3:** stati, guerre dagli eventi, economia, militare, eserciti, territorio, diplomazia, attività, anomalie.

---

## 13. Compatibilità con i vecchi esperimenti

Tutti i report sono stati rigenerati con il generatore della 1.4, comprese le 11 corse della fase 1.2.
- **Nuove sezioni:** dicono «non registrato nella corsa» per debito, prezzi, scorte, fatica, guerre, assedi e regni.
- **Alleanze e superficie posseduta:** disponibili anche per le corse vecchie, perché si ricostruiscono dagli eventi e dalle geometrie.
- **Tabelle nuove:** per le corse vecchie contengono solo l'intestazione, senza righe inventate.

**Corse superate in questa fase:** `overhead_1_4` e `stats14_*` sono state fatte con una prima versione del binario 1.4, poi sovrascritta per errore dalla versione definitiva, che aggiunge `held_not_owned`. Le ho rifatte come `overhead_1_4_final` e `stats14b_*`, e il registro `runs/campaign.jsonl` lo dichiara. Le vecchie restano sul disco ma non sono usate nei report.

---

## 14. Test eseguiti

| Suite | Superati | Saltati | Falliti |
|---|---:|---:|---:|
| CI (`aeternum_tests`) | 1281 | 1 | 0 |
| Release (`aeternum_tests`) | 1281 | 1 | 0 |
| `test_report.js` | 22 | 0 | 0 |
| `test_validation.js` | 12 | 0 | 0 |

**Note sulle suite C++:**
- Eseguite in sequenza, dopo l'ultima modifica.
- **Test saltato:** `Grib.ReadsARealEra5FileWhenOneIsGiven`, perché `AETERNUM_GRIB_SAMPLE` non è impostata.
- **Test nuovi:** 7.
  - `Phase14Economy`: debito e prezzi con scorte;
  - `Phase14Military`: fatica e rifornimento; assedi; guerre;
  - `Phase14Politics`: regni;
  - `Phase14Territory`: province tenute ma non possedute.
- Nessun test esistente modificato.
- **Determinismo:** `LabDeterminism` confronta il checksum di una corsa del laboratorio con statistiche delle guerre attive e di una corsa normale; risultano identici.

**Test JavaScript nuovi**, 5:
- superfici;
- misure della 1.4 con unità, pesi e formule;
- corse vecchie;
- schede nazionali, comprese quelle degli Stati scomparsi;
- catalogo.

---

## 15. Risultati dei confronti

**Il confronto tra le tre corse brevi è in `reports/comparisons/stats14_three_seeds_1444_1494/`:**
- seed 1444, 7 e 125;
- 50 anni;
- una sola configurazione del motore;
- valori al 1494-01-01.

| Misura | Corse con il dato | Media | Min | Max |
|---|---|---:|---:|---:|
| Spesa militare / entrate del periodo, % | 3/3 | 15,9 | 14,7 | 17,0 |
| Prezzo reale dei cereali, mediana tra mercati, millesimi di d.c. per unità | 3/3 | 29,0 | 29,0 | 29,0 |
| Fatica media ponderata nel periodo, punti | 3/3 | 0,7 | 0,4 | 1,1 |
| Rifornimento medio ponderato nel periodo, % | 3/3 | 97,2 | 95,5 | 99,2 |
| Guerre concluse con obiettivo raggiunto | 3/3 | 1,3 | 1,0 | 2,0 |
| Assedi vinti nel decennio | 3/3 | 1,7 | 1,0 | 2,0 |
| Alleanze in vigore | 3/3 | 35,0 | 34,0 | 36,0 |
| Alleanze finite dall'inizio | 3/3 | 0 | 0 | 0 |
| Debito bancario residuo, d.c. | 3/3 | 0 | 0 | 0 |

**Il confronto tra corse nuove e vecchie è in `reports/comparisons/mixed_old_and_new_runs/`:**
- 2 corse della 1.4 e un'esplorativa della 1.2;
- segnala «2 configurazioni diverse del motore»;
- per la fatica scrive «2/3»: la corsa vecchia non ha il dato e non entra nella media.

**Il confronto dei 10 seed della fase 1.2** è rigenerato con le nuove colonne, che lì risultano «0/10» per le misure non registrate.

---

## 16. Misurazione dell'overhead

Stessa corsa, seed 1444 dal 1444 al 1464, eseguita da sola, una dopo l'altra:

| Binario | Tempo di simulazione | Memoria privata, picco | File JSONL | Checksum |
|---|---:|---:|---:|---|
| 1.3 | 76,88 s | 409,4 MB | 0,26 MB | `48e57b7b3d9c32ca` |
| 1.4, prima versione | 76,20 s | 409,2 MB | 1,4 MB | `48e57b7b3d9c32ca` |
| 1.4, definitivo | 76,85 s | 409,5 MB | 1,32 MB | `48e57b7b3d9c32ca` |

- **Tempo:** la differenza (−0,04% e −0,9%) è nel rumore. Le statistiche giornaliere di regni, assedi e guerre costano meno della variabilità tra due corse.
- **Memoria:** invariata.
- **Archivi:** circa 54 KB all'anno contro 7,8 KB. Il più pesante è `markets.jsonl`, 1,1 MB in 50 anni, con 126 mercati × 11 merci ogni dieci anni.
- **Stima per una campagna completa:** circa 20 MB di JSONL, non misurata.
- **Report:** 62 MB per tutti gli esperimenti e i confronti.

---

## 17. Problemi ancora aperti

1. Le metriche che il motore non tiene (§10) richiedono modifiche al motore, da autorizzare.
2. Le corse della 1.2, comprese la campagna completa e i 10 seed, non hanno le nuove metriche. Per averle andrebbero rifatte con il binario 1.4. Le 10 esplorative richiedono circa 41 minuti; la campagna completa circa un'ora.
3. I nomi delle dinastie generate dal motore sono spesso vuoti: il report mostra l'id.
4. La classificazione `broken_by_relief` usa una finestra di 10 giorni. È una scelta del registro, non del motore, ed è documentata.
5. Le quattro criticità strutturali della 1.2 restano immutate e misurate:
   - sviluppo fermo intorno a 5;
   - tesori in accumulo;
   - territorio immobile, con prevalenza di vassallaggi;
   - alleanze mai interrotte.
6. **Mio errore:** ho sovrascritto il binario della prima versione 1.4 (§13).

---

## 18. Stato finale di Git

| Voce | Valore |
|---|---|
| Commit | `68796ca` |
| Voci totali | **258**: 83 modificate, 175 non tracciate; nessuna nuova rispetto all'inizio della fase |
| In stage | 0 |
| Commit o push | Nessuno |

**File toccati in questa fase:**

| File | Modifica |
|---|---|
| `src/sim/world_activity.*`, `src/sim/lab.cpp`, `tests/test_simulation_lab.cpp` | Già non tracciati |
| `src/sim/war_stats.hpp`, `.cpp`, `src/sim/war_peace.cpp` | Già modificati. Due campi della nota diagnostica di fine guerra, `goal_met` e `clauses`, non letti da alcuna regola |
| `tools/simulation_lab/` | `report14.js`, `province_area.js`, `derived/`, `configs/metrics_catalog.json`, nuove corse e report; dentro `tools/`, già non tracciata |

**Nessuna operazione distruttiva**, a parte la sovrascrittura del binario di cui sopra. Gioco grafico mai avviato. Nessun processo rimasto attivo.
