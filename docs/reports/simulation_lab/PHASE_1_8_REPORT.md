# Fase 1.8: gestione delle tesorerie e spesa produttiva

## 1. Sintesi

**Audit.** Gli impieghi del denaro nel motore sono più dei tre indicati nella fase 1.6. Oltre a rimborsare i debiti, abbassare le imposte e investire, l'IA degli Stati:
- fonda una compagnia commerciale;
- firma contratti di fornitura del grano;
- recluta, paga i comandanti e compra le provviste delle campagne;
- paga riparazioni, riscatti e doni.

Nessuno di questi impieghi, però, è limitato dal denaro:
- le compagnie (257, una per Stato) non hanno mai avuto un'operazione rimasta senza capitale (`unfunded` = 0 in cento anni);
- i contratti del grano coprono già tutta la carenza che i mercati possono servire;
- le altre spese non hanno opportunità in più da finanziare.

**Il denaro si accumula perché il modello non ha esigenze da finanziare, non perché all'IA manchi una regola per spendere.**

**Selezione.** Su 14 candidati esaminati (§5) uno solo supera i criteri d'ammissione: il **sollievo fiscale**. Usa una leva che esiste, il livello delle imposte, con effetti già simulati su stabilità, entrate, fazioni e malcontento.
- **Quando si attiva:** uno Stato in pace, senza debito, senza disavanzo e con più di 60 mesi di entrate in tesoro abbassa le imposte. 60 mesi coprono la perdita di tesoro peggiore misurata in dieci anni.
- **Quando si revoca:** le imposte tornano normali in guerra, in disavanzo o sotto 36 mesi.
- **Le altre categorie sono rimandate**, ciascuna con il motivo e la dipendenza: infrastrutture, fortificazioni, amministrazione, diplomazia, credito.

**Esperimento.** Sette corse da 100 anni, tre seed, la politica base contro quella sperimentale, orizzonte 240 mesi in entrambe. Lo stesso binario per tutte; una ripetizione identica.

| Seed 1444, 7, 125 | Base | Sperimentale |
|---|---:|---:|
| Tesoro del mondo nel 1544, d.c. | 337.615–348.082 | 444.602–452.234 |
| Mesi di entrate (mediana) | 454–476 | 531 |
| Stabilità media dell'ultimo anno (−3 … +3) | 0,00–0,02 | 2,77–2,81 |
| Entrate del secolo, d.c. | 1,11–1,14 milioni | 1,25–1,27 milioni |
| Investimenti nello sviluppo | 2.477–2.502 | 2.859–2.939 |
| Uomini in armi nel 1544 | 237–259 mila | 248–281 mila |
| Bancarotte, Stati in crisi, debito | 0 | 0 |

**Il sollievo fiscale non risolve la criticità B: la peggiora.**
- La stabilità sale quasi al massimo, e la stabilità moltiplica tutte le entrate.
- Le imposte riscosse restano uguali, la produzione cresce del 23% e le uscite crescono poco.
- Risultato: il 28–32% di tesoro in più.
- Effetto collaterale positivo: la stabilità alza il guadagno degli investimenti, che crescono del 15–19%. Oltre 1.170 province superano il livello 5 e l'arresto dello sviluppo non si osserva più entro il 1544.

**Raccomandazione (§21):**
- **Non adottare** il sollievo fiscale come soluzione della B.
- Va eventualmente valutato a parte come politica di stabilità, sapendo che aumenta l'accumulo.
- La B richiede esigenze di spesa che il modello non ha ancora: costi che crescano con la ricchezza, mercati, infrastrutture con effetti geografici, istituzioni. Sono priorità dedicate (§20).

Il default resta: orizzonte 240, politica base.

## 2. Baseline iniziale

| Voce | Atteso dalla 1.7 | Verificato |
|---|---|---|
| Commit, branch | `68796ca`, main | `68796ca`, main |
| Git | 260 voci (83 M, 177 ??), niente in stage | 260 (83 M, 177 ??), 0 in stage |
| Save format | 26 | 26, invariato a fine fase |
| Test JS | horizon 4, telemetry 18, anomaly 43, report 22, validation 12 | Uguali |
| CI e Release | 1291 superati, 1 saltato | Rieseguiti (§17) |

## 3. Audit economico

**Metodo:**
- lettura del codice: `economy.cpp`, `ai.cpp`, `merchants.cpp`, `goods.cpp`, `military.cpp`, `diplomacy.cpp`, `politics.cpp`, `war_crown.cpp`, `policy.cpp`;
- ricerca di ogni movimento del tesoro (`trace_treasury`, `spend_on_people`);
- le corse `h17_240_*` della fase 1.7 (seed 1444, 7, 125; 1444–1544), con i registri mensili della telemetria e i salvataggi finali.

### Perché le economie accumulano

- **Avanzo strutturale:** in un secolo il registro chiude in attivo del 33% delle entrate. Seed 1444: entrate 1.127.465 d.c., uscite 754.384.
- **Uscite proporzionali:** sono fissate dalle regole in proporzione a sviluppo e province (corte, amministrazione, manutenzione) o alle imposte (riscossione). Nessuna cresce con la ricchezza accumulata.
- **Militare:** l'IA lo dimensiona sulle entrate, non sul tesoro.
- **Investimenti:** a 240 mesi si fermano al livello 5 (fasi 1.6–1.7).

### Risorse e obbligazioni

| Voce | Misura |
|---|---|
| Debito | Nessuno Stato ne ha, nei tre seed |
| Obbligazioni future | Nessuna rata dovuta. Riparazioni e riscatti nascono solo dalle paci |
| Rischio misurato | Perdita di tesoro in dieci anni, su 77.700 finestre Stato-anno: 9 mesi di entrate al 99° percentile, 25 al 99,9°, 58 al massimo |
| Disavanzi annui | 292 anni-Stato su circa 77.000. Mediana 0,7 mesi di entrate, massimo 11 |

### Spese che esistono

Tutte elencate al §4.

### Esigenze senza una spesa corrispondente

| Esigenza | Che cosa manca |
|---|---|
| Carenze di merci essenziali (riducono le entrate delle province) | Il denaro non è il vincolo: i contratti coprono già ciò che i mercati possono fornire |
| Malcontento e stabilità | Leva esistente, il livello delle imposte: è il meccanismo scelto |
| Difesa | Le fortificazioni dipendono dallo sviluppo, non si comprano |
| Amministrazione | Nessuna variabile su cui agire (la quota di riscossione è una regola fissa) |

## 4. Entrate e uscite esistenti

**Entrate.** Seed 1444, secolo, d.c.:

| Voce | Origine | Frequenza | Formula | Nel `Ledger` | Totale |
|---|---|---|---|---|---:|
| Imposte | `add_province`, `economy.cpp` | Mensile | sviluppo × 1/anno × livello delle imposte (0,75 / 1 / 1,3) × (1 + 0,1 × stabilità) × approvvigionamento | `tax` | 841.555 |
| Produzione | `add_province` | Mensile | sviluppo × 0,5/anno (+25% sulla costa) × (1 + 0,1 × stabilità) × approvvigionamento | `production` | 445.959 |
| Imposte non riscosse | `collect_taxes` | Mensile | Quanto la popolazione non può pagare con il suo denaro | `uncollected`, sottratto | −160.049 |
| Dividendi delle compagnie | `merchants.cpp` | Gennaio | 30% dell'utile | No | — |
| Dazi e diritti di mercato | `merchants.cpp`, `goods.cpp`, `trade.cpp` | Mensile | Politica commerciale | No | — |
| Riparazioni e riscatti | `war_crown.cpp` | Dalle paci | Clausole | No | — |
| Prestiti bancari | `take_loan` | A richiesta | 12 mesi di entrate | No | — |

**Uscite.** Seed 1444, secolo, d.c.:

| Voce | Origine | Chi decide | Nel `Ledger` | Totale |
|---|---|---|---|---:|
| Corte | 0,02 al mese per punto di sviluppo | Automatica | `court` | 199.187 |
| Amministrazione | 0,05 al mese per provincia, crescente | Automatica | `administration` | 134.508 |
| Riscossione | 15% delle imposte | Automatica | `collection` | 126.246 |
| Manutenzione dello sviluppo | 0,03 al mese per punto sopra la base | Automatica | `upkeep` | 113.362 |
| Esercito | Mantenimento di reggimenti e comandanti | IA militare | `military` | 167.149 |
| Rinforzi | Uomini rimpiazzati | Automatica, se il tesoro può | `reinforcement` | 7.322 |
| Campagne | Ciò che le armate comprano | IA militare | `campaign` | 6.482 |
| Guerra | Terra bruciata, ricostruzione, acquisti nelle città | IA militare | `war` | 129 |
| Interessi | 5% annuo sul debito | Automatica | `interest` | 0 |
| Investimenti nello sviluppo | `invest_in_province` | IA economica | No (tesoro) | 29.962 |
| Reclutamento, comandanti | `recruit`, `hire_commander` | IA militare | No (tesoro) | — |
| Capitale delle compagnie | `found_company` | IA dei mercanti, una volta | No (trasferimento) | — |
| Contratti di grano | `sign_contract` | IA dei mercanti | No | — |
| Doni | `send_gift` | Solo il giocatore | No | — |

**Identità contabile verificata** (seed 1444, secolo, d.c.):

| Voce | d.c. |
|---|---:|
| Saldo del registro | 373.081 |
| Investimenti | −29.962 |
| Altri movimenti, fuori dal registro | +3.716 |
| Variazione del tesoro | **346.835** |

- Gli altri movimenti valgono +24.167 e −20.452 lordi: compagnie, dividendi, reclutamenti, mercati, paci.
- Seed 7: −2.209. Seed 125: +4.335.
- Nessuna voce contata due volte: gli investimenti escono dal tesoro e non dal registro.

**Profilo degli Stati.** Alla fine, seed 1444, politica base:

| Profilo | Criterio | Stati |
|---|---|---:|
| Tesoro molto basso | Sotto 24 mesi di entrate in qualche rilevazione dopo il 1454 | 8 |
| In disavanzo | Anni-Stato con saldo negativo nel secolo | 88 anni-Stato |
| Con debito | Debito > 0 | 0 |
| Liquidità elevata e crescente | Episodi ECO-LIQ di gravità High (fase 1.5) | 117 Stati-episodi |
| Ricchi e inattivi | GEO-POWER (fase 1.5) | 7–8 grandi potenze |
| In guerra | Tesoro mediano degli Stati in guerra | 30 mesi |
| In pace | Tesoro mediano degli Stati in pace | 237 mesi |

## 5. Catalogo dei possibili impieghi

Criteri d'ammissione:
1. beneficio simulato;
2. una variabile su cui agire;
3. costo contabile verificabile;
4. valutabile dall'IA;
5. nessuna priorità successiva anticipata;
6. testabile.

| Area | Meccanismo | Beneficio concreto | Dati e struttura | Complessità | Rischio | Decisione |
|---|---|---|---|---|---|---|
| A. Sviluppo | Più investimenti nello sviluppo | Sì | Esiste | — | — | **Escluso:** è la criticità A, studiata nella 1.7, fuori perimetro |
| A. Sviluppo | Ricapitalizzare la compagnia di Stato | Solo se il capitale limita il commercio | `unfunded` misura il commercio mancato | Bassa | Basso | **Escluso: `unfunded` = 0** per tutte le 317 imprese in cento anni. Spesa decorativa |
| A. Sviluppo | Più compagnie per Stato | Come sopra | `companies.per_state = 1` | Bassa | Medio | **Escluso:** stesso motivo |
| B. Infrastrutture | Strade, collegamenti | Non simulato: i collegamenti non si comprano | Nessuna variabile acquistabile | Alta | Alto | **Rimandato:** serve un modello geografico degli effetti |
| B. Infrastrutture | Porti | Non simulato | Nessuna marina | Alta | Alto | **Rimandato:** dipende dalla marina |
| B. Infrastrutture | Strutture commerciali | Non simulato | Mercati | Alta | Alto | **Rimandato:** priorità dei mercati regionali |
| C. Difesa | Fortificazioni | Il livello dipende dallo sviluppo | Nessuna variabile acquistabile | Media | Medio | **Rimandato:** servirebbe una nuova meccanica |
| C. Difesa | Reclutamento, riserve, provviste | Esiste | `recruit`, `buy_provisions` | — | **Alto** | **Escluso:** aumenterebbe gli eserciti (vincolo del §5.4) |
| D. Amministrazione | Efficienza della riscossione | Non esiste una variabile acquistabile | `tax_collection_share` è una regola | Alta | Medio | **Rimandato:** servono istituzioni simulate |
| D. Amministrazione | **Sollievo fiscale** | **Sì:** stabilità (entrate, guerre, successioni, malcontento, fazioni), meno imposte non riscosse | `tax_level`, `tax_levels` in `economy.json`, `set_tax_level` | **Bassa** | Medio | **Implementato** |
| E. Diplomazia | Doni | Opinione | `send_gift` | Bassa | **Alto** | **Rimandato alla 1.9:** l'opinione scarta già il 77% dei bersagli (fase 1.6) |
| E. Diplomazia | Finanziare alleati | Nessuno chiede prestiti | `lend` presta solo a mercanti | Media | Medio | **Escluso:** nessuna domanda |
| F. Credito | Rimborso anticipato | Nessun debito | `repay_loan` | — | — | **Escluso:** nessun debito in nessun seed |
| G. Crisi | Contratti di grano in più | Le carenze riducono le entrate | `sign_contract` | Bassa | Basso | **Escluso:** il contratto copre già tutta la carenza servibile; il vincolo è il grano, non il denaro |

## 6. Meccanismo selezionato: sollievo fiscale

**Perché lui:**
- unica leva esistente il cui effetto è simulato e può essere comprato con il denaro, cioè con le imposte non riscosse;
- costo visibile nel registro, alla voce `tax`;
- l'IA già la usa per la stabilità molto bassa;
- nessun salvataggio da cambiare (`tax_level` è già salvato);
- nessuna priorità futura anticipata.

**Perché uno solo:** nessun altro candidato supera i criteri (§5). Non è stato inventato un secondo impiego per completare la fase.

**Effetti simulati, dal codice:**
- `stability_monthly` del livello basso: +0,05 al mese contro la deriva di 0,02 verso zero;
- la stabilità moltiplica tutte le entrate (`income_per_point` 0,10);
- `war_gate`: uno Stato instabile non dichiara guerra;
- stanchezza di guerra;
- pressione di successione e abdicazioni;
- malcontento (`grievances`);
- fazioni che vogliono imposte basse o alte (`interest_effect`);
- meno imposte non riscosse, perché la popolazione paga più facilmente.

## 7. Architettura implementata

| Modifica | File |
|---|---|
| `AiEconomyPolicy::fiscal_relief` (spento per difetto), `relief_reserve_months = 60`, `relief_floor_months = 36` | `src/sim/ai.hpp` |
| `fiscal_relief()`, chiamato dopo il rimborso dei debiti e la regola della stabilità, prima degli investimenti | `src/sim/ai.cpp` |
| `EngineRules::economic_policy = "baseline"`, passato all'IA economica | `src/sim/engine.hpp`, `src/sim/engine.cpp` |
| `--economic-policy baseline\|experimental`, ogni altro valore rifiutato; `experimental` nei `flags` | `src/sim/lab.hpp`, `src/sim/lab.cpp` |
| L'intestazione della telemetria dichiara la politica | `src/sim/decision_telemetry.*` |
| `horizon.js compare --by policy`, con le misure della 1.8 | `tools/simulation_lab/horizon.js` |

**Garanzie:**
- **Gioco invariato:** gioco, `run` ed esportazione usano sempre `baseline`.
- **Nessun sorteggio aggiunto:** la regola è una funzione deterministica dello stato.
- **Nessun nuovo campo salvato**, save format 26 invariato.
- **Una sola variabile:** la base e la sperimentale differiscono solo per questa regola; l'orizzonte resta 240 in entrambe.

## 8. Politica di gestione delle tesorerie

| Passo | Regola | Motivo |
|---|---|---|
| 1. Obbligazioni dovute | Rimborso dei debiti, invariato | Prima del sollievo: chi ha debiti non riduce le imposte |
| 2. Stabilità finanziaria | Regola esistente: con stabilità sotto −2 le imposte scendono | Invariata |
| 3. Riserva | 60 mesi di entrate | Copre la perdita peggiore misurata in dieci anni (58 mesi) |
| 4. Necessità urgenti | In guerra o in disavanzo nessun sollievo. Se già attivo, le imposte tornano normali | Le perdite di tesoro avvengono in guerra; gli Stati in guerra hanno in mediana 24–33 mesi |
| 5. Soglia di ritorno | Sotto 36 mesi le imposte tornano normali | Isteresi: evita di cambiare le imposte ogni mese |
| 6. Stato instabile | Non rialza le imposte | Non annulla la regola della stabilità |
| 7. Opportunità produttive | Investimenti, invariati, dopo il sollievo | L'orizzonte resta 240 |

**Differenze tra Stati, solo dalle loro condizioni:**
- in guerra o in pace;
- con o senza debito;
- in disavanzo o no;
- con tanto o poco tesoro, in mesi delle proprie entrate (quindi grandi e piccoli sono trattati in proporzione);
- stabili o instabili.

Nessun bonus per nazione. Gli Stati subordinati seguono la stessa regola, perché le loro imposte sono interne.

## 9. Telemetria

Nuovo sottosistema `treasury` nella telemetria esistente (`decision_telemetry`), senza un secondo sistema.

| Decisione | Esiti e motivi |
|---|---|
| `fiscal_relief` | `executed: reserve_above_need`; `rejected: reserve_below_need, at_war, deficit, debt_outstanding`; `selected: relief_kept`; `unavailable: no_income`; `failed: tax_level_refused` |
| `fiscal_relief_end` | `executed: reserve_below_floor, at_war, deficit`; `blocked: unstable`; `failed: tax_level_refused` |

**Valori registrati:**
- tesoro in mesi di entrate e le due soglie;
- livello delle imposte e stabilità;
- entrate del mese;
- imposte rinunciate nel mese.

**Seed 1444, sperimentale:**
- 354 sollievi avviati, dal 1450, con mediana nel 1465;
- 61.270 valutazioni rinviate perché il tesoro era sotto il fabbisogno, 4.437 per guerra, 273 per disavanzo, 17 per debito;
- revoche: 92 per guerra, 9 per disavanzo, 1 perché sotto la soglia di ritorno;
- 160 revoche bloccate perché lo Stato era instabile.

**Limite trovato:** il campo `tax_forgone_month` vale zero quando il sollievo è già attivo, perché il livello è già basso. La stima del mancato gettito della telemetria (395–421 d.c.) è quindi **incompleta e non va usata**. Il costo reale si misura confrontando il registro delle due politiche (§12).

## 10. Risultati per seed

Valori nell'ordine base / sperimentale. Fonte: `reports/comparisons/policy_baseline_experimental_three_seeds/` (`comparison.md`, `per_run.csv`).

| Metrica | Seed 1444 | Seed 7 | Seed 125 |
|---|---|---|---|
| Tesoro del mondo, d.c. | 348.040 / 446.293 | 337.615 / 444.602 | 348.082 / 452.234 |
| Tesoro mediano di uno Stato, d.c. | 639 / 785 | 638 / 780 | 638 / 776 |
| Tesoro massimo di uno Stato, d.c. | 18.073 / 23.683 | 13.791 / 23.671 | 19.337 / 25.369 |
| Mesi di entrate, mediana | 470 / 531 | 476 / 531 | 454 / 531 |
| Entrate del secolo, d.c. | 1.127.465 / 1.250.628 | 1.144.783 / 1.265.506 | 1.114.982 / 1.245.208 |
| di cui imposte | 841.555 / 843.080 | 839.918 / 846.116 | 845.605 / 849.177 |
| di cui produzione | 445.959 / 549.832 | 446.241 / 547.595 | 447.365 / 554.203 |
| Imposte non riscosse | 160.049 / 142.284 | 141.376 / 128.204 | 177.988 / 158.173 |
| Uscite del secolo, d.c. | 754.384 / 775.971 | 775.424 / 786.764 | 742.647 / 765.513 |
| Quota delle entrate spesa | 69,6% / 65,0% | 70,4% / 65,2% | 69,3% / 64,6% |
| Stabilità media, ultimo anno | 0,004 / 2,768 | 0,014 / 2,770 | 0,022 / 2,811 |
| Stati con imposte basse alla fine | 12 / 254 | 15 / 253 | 13 / 255 |
| Investimenti nello sviluppo | 2.479 / 2.859 | 2.502 / 2.931 | 2.477 / 2.939 |
| Spesa per lo sviluppo, d.c. | 29.962 / 37.514 | 30.291 / 38.858 | 30.019 / 39.094 |
| Province sopra il livello 5 | 99 / 452 | 108 / 510 | 97 / 529 |
| Sviluppo medio finale | 5,04 / 5,26 | 5,05 / 5,30 | 5,04 / 5,31 |
| Uomini in armi nel 1544 | 240.000 / 275.000 | 259.000 / 281.000 | 237.175 / 247.891 |
| Spesa militare / entrate | 16,1% / 15,2% | 17,7% / 15,8% | 15,2% / 14,2% |
| Anni-Stato in disavanzo | 88 / 148 | 132 / 94 | 72 / 87 |
| Tesoro mediano degli Stati in guerra, mesi | 30 / 49 | 33 / 29 | 24 / 30 |
| Guerre dichiarate | 97 / 103 | 125 / 123 | 74 / 84 |
| Cambi di proprietario | 44 / 53 | 77 / 68 | 43 / 48 |
| Bancarotte, debito, Stati in crisi | 0 / 0 | 0 / 0 | 0 / 0 |

## 11. Confronto base e sperimentale

- **Sistematiche nei tre seed:**
  - tesoro (+28–32%);
  - stabilità (da circa 0 a +2,8);
  - produzione (+23%);
  - entrate (+10–12%);
  - investimenti (+15–19%);
  - uomini in armi (+4–15%);
  - quota spesa (−4,4 a −5,4 punti);
  - episodi gravi di eccesso di liquidità (125–133 contro 191–207).
- **Non sistematiche:** guerre, cambi di proprietario, anni in disavanzo e liquidità degli Stati in guerra cambiano in direzioni diverse a seconda del seed.

**Valutazione secondo le regole del brief:**
- **Riduce i tesori?** No, li aumenta.
- **Crea spese inutili?** No: non crea spese.
- **Porta Stati in crisi?** No.
- **Finanzia necessità reali?** Migliora la stabilità e le entrate, cioè un beneficio reale, ma non dà al denaro un impiego.

## 12. Effetti sulle tesorerie

**Costo del sollievo, misurato sul registro:**
- le imposte riscosse sono quasi uguali (+0,2–0,5%), perché il livello più basso (×0,75) è compensato dalla stabilità più alta (×1,28) e da meno imposte non riscosse (−10–11%);
- la produzione non dipende dal livello delle imposte: cresce con la stabilità, +23%.

**Il gettito quindi non diminuisce, aumenta:** in questo modello la stabilità vale più di un quarto delle imposte.

**Conseguenza:**
- il tesoro cresce più in fretta: +98.000–107.000 d.c. nel 1544;
- i mesi di entrate salgono da 454–476 a 531;
- il tesoro massimo di uno Stato sale da 13.791–19.337 a 23.671–25.369 d.c.;
- la distribuzione non cambia: Gini 0,594–0,604 contro 0,602–0,604.

## 13. Effetti sullo sviluppo

**Un effetto non previsto, ma spiegato dal codice.** Il prezzo di un punto si calcola sul guadagno nominale a stabilità zero (`investment_cost`); il rientro usa il guadagno effettivo, che cresce con la stabilità (`development_gain`).

A stabilità +2,8 il guadagno effettivo è circa 1,28 volte il nominale. Il rientro di un punto al livello 5 scende così da 288 a circa 225 mesi, entro l'orizzonte di 240.

**Risultato:**
- 452–529 province sopra il livello 5, contro 97–108;
- 2.859–2.939 investimenti contro 2.477–2.502;
- nessun arresto di 20 anni entro il 1544 in nessuno dei tre seed: la criticità A risulta «diversa dalla baseline» nel registro della fase 1.5.

L'orizzonte non è stato cambiato: resta 240 in entrambe le politiche.

## 14. Effetti sulle capacità militari

- **Uomini in armi:** +4–15% a fine corsa (240.000 → 275.000; 259.000 → 281.000; 237.175 → 247.891), perché l'IA militare dimensiona l'esercito sulle entrate.
- **Spesa militare sulle entrate:** cala di un punto (da 15,2–17,7% a 14,2–15,8%).
- **Liquidità in guerra:** la mediana degli Stati in guerra non cambia in modo coerente (30 → 49, 33 → 29, 24 → 30 mesi).

La regola non tocca il reclutamento: l'aumento viene solo dalle entrate.

## 15. Sostenibilità economica

| Metrica | Base | Sperimentale |
|---|---:|---:|
| Tesori negativi, debito, bancarotte, Stati in crisi alla fine | 0 | 0 |
| Stati sotto 24 mesi di entrate dopo il 1454 | 8–12 | 10–14 |
| Anni-Stato in disavanzo | 72–132 | 87–148 |
| Stati in attivo, mediana degli anni | 99,6–99,8% | 99,6% |

La politica è sostenibile: nessuno Stato scende sotto zero. Nella sperimentale qualche Stato in più si avvicina alla riserva, ma il sollievo si revoca in guerra e in disavanzo come previsto (92 + 9 revoche nel seed 1444).

## 16. Anomalie rilevate

Con il catalogo della fase 1.5, seed 1444, episodi di gravità High o Critical per regola:

| Regola | Base | Sperimentale |
|---|---:|---:|
| ECO-LIQ, eccesso di liquidità | 117 | 191 |
| GEO-POWER | 7 | 8 |
| ECO-DEV | 2 | 3 |
| ECO-DEV-W, arresto dello sviluppo | 1 | 0 |
| GEO-TERR | 1 | 0 |
| ECO-DEF | 0 | 1 |
| POL-ALL-W, POL-BLOCK, POL-CIV, ECO-LIQ-W | 1 ciascuna | 1 ciascuna |

**Nei tre seed:** 125–133 episodi gravi contro 191–207, quasi tutti ECO-LIQ.

**Criticità strutturali:**
- A diventa «diversa dalla baseline», perché l'arresto non si osserva;
- B resta confermata;
- C risulta «diversa» nel seed 1444;
- D resta confermata.

Nessun errore tecnico, 0 violazioni degli invarianti in tutte le corse.

## 17. Test e validazione

| Suite | Superati | Falliti | Saltati |
|---|---:|---:|---:|
| CI (1301 test, 316 s) | 1300 | 0 | 1 |
| Release (1301 test, 333 s) | 1300 | 0 | 1 |
| `test_horizon.js` | 4 | 0 | 0 |
| `test_telemetry.js` | 18 | 0 | 0 |
| `test_anomaly.js` | 43 | 0 | 0 |
| `test_report.js`, con la campagna completa | 22 | 0 | 0 |
| `test_validation.js` | 12 | 0 | 0 |

**Test saltato:** `Grib.ReadsARealEra5FileWhenOneIsGiven`. Richiede un file ERA5 reale indicato da `AETERNUM_GRIB_SAMPLE`, che non è impostata. È **saltato, non superato**.

Le due suite sono state eseguite una dopo l'altra, mai in parallelo; a fine fase non resta nessun processo `aeternum_tests`.

**Test C++ nuovi (9).**

`Phase18FiscalRelief`, sette test in `tests/test_economy.cpp`:
- spento per difetto: uno Stato ricco della base non abbassa mai le imposte;
- Stato ricco in pace: imposte basse entro un mese, stabilità più alta del controllo, imposte del registro più basse (il costo è nel registro, senza voci nuove);
- Stato sotto la riserva: nessun sollievo;
- guerra: nessun sollievo, e un sollievo attivo si revoca;
- tesoro sotto la soglia di ritorno: imposte normali, ma non se lo Stato è instabile;
- debito: rimborsato prima del sollievo;
- determinismo: lo stesso mondo dà lo stesso checksum.

`Phase18Policy`, due test in `tests/test_simulation_lab.cpp`:
- base per difetto, ogni altro valore rifiutato da riga di comando e da API;
- la sperimentale è un'altra configurazione dello stesso motore: binario, sorgenti e regole uguali, chiave diversa, `flags` con la politica. `baseline` detto è uguale al default.

**Non testati in modo dedicato:**
- Stati subordinati, che seguono la stessa regola senza casi speciali;
- la spesa massima, perché il meccanismo non spende ma rinuncia a un'entrata.

**Compatibilità:**
- i salvataggi non cambiano (save format 26);
- la telemetria della 1.6 è estesa con un sottosistema;
- il catalogo delle anomalie della 1.5 e i report leggono le nuove corse senza modifiche.

## 18. Determinismo e checksum

| Confronto | Checksum | File |
|---|---|---|
| Base, seed 1444, contro 1.7 a 240 mesi | `fb97e76cafd02172` = | identici |
| Base, seed 7 | `70dd6df3ef6af44c` = | identici |
| Base, seed 125 | `b4bbc23ae55a65ff` = | identici |
| Sperimentale, seed 1444, corsa e ripetizione | `d8cc3c8730df4222` = | file e telemetria identici |
| Sperimentale, seed 7 | `283d7acbc18076e4` | — |
| Sperimentale, seed 125 | `47ec9eb593133775` | — |

**Identità:**
- un motore (binario `84c2ed22…`);
- due configurazioni: base `a298041ae2a8`, sperimentale `f21b92ef7efd`.

**La base del nuovo binario è identica, byte per byte, alle fasi 1.6 e 1.7:** la modifica non cambia il gioco quando è spenta.

## 19. Overhead

| Misura | Valore |
|---|---|
| Tempo, sette corse insieme | Base 1.687–1.713 s; sperimentale 1.613–1.639 s. Tempi per decennio regolari, nessuna pausa |
| Memoria a fine corsa | 314–329 MB, uguale nelle due politiche |
| Telemetria | Base 71 MB; sperimentale 94–95 MB per le righe `relief_kept`, una per Stato e anno |
| Analisi offline | 43,5 s per il confronto delle sette corse (`horizon.js --by policy`, con anomalie e decisioni) |
| Costo della regola | Una funzione per Stato e mese, solo con la politica sperimentale. Nessun costo misurabile: la sperimentale è stata perfino più veloce |

## 20. Problemi non risolti

1. **La criticità B resta aperta**, e con il sollievo fiscale peggiora.
2. **Il modello non contiene esigenze da finanziare con il denaro accumulato:**
   - le spese automatiche sono proporzionali allo sviluppo e alle province;
   - gli impieghi a scelta sono saturi (compagnie, contratti) o legati alla guerra.
3. **Il campo `tax_forgone_month`** della telemetria è incompleto quando il sollievo è già attivo (§9). Da correggere se la politica proseguirà.
4. **L'effetto sullo sviluppo (§13)** mostra un'incoerenza del motore, nota ma non corretta:
   - il prezzo usa il guadagno a stabilità zero, il rientro il guadagno effettivo;
   - per questo la stabilità sposta l'arresto dello sviluppo.
5. **Tre seed e un secolo**, come nella 1.7.

**Dipendenze per le fasi future:**
- **mercati regionali e commercio:** le compagnie non sono limitate dal capitale; servirebbe un commercio più ampio;
- **porti e trasporti marittimi:** dipendono dalla marina;
- **infrastrutture terrestri:** serve un modello di effetti geografici verificabile (collegamenti acquistabili);
- **demografia e consumi:** non simulati, non inventati;
- **istituzioni e capacità amministrativa:** servono sistemi di gioco effettivi; la quota di riscossione oggi è una regola fissa;
- **diplomazia:** doni e finanziamento degli alleati dopo l'analisi dell'opinione della 1.9.

## 21. Raccomandazione

**Dati:**
- il sollievo fiscale porta la stabilità quasi al massimo, aumenta entrate, investimenti ed eserciti;
- nessun rischio finanziario misurato;
- aumenta l'accumulo di tesoro del 28–32%.

**Interpretazione:** come soluzione della B fallisce. Il motivo è strutturale: nel modello stabilità e sviluppo aumentano le entrate più delle uscite, e il denaro in più non ha impieghi.

**Proposta:**
- **Non adottare** la politica sperimentale per la B. Resta disponibile nel laboratorio.
- **Valutarla eventualmente come politica di stabilità**, in una fase dedicata, insieme alla correzione dell'incoerenza del §13. Altrimenti sposta anche la criticità A.
- **Per la B:** una fase che introduca esigenze reali legate alla ricchezza, cioè costi che crescono con il tesoro o con il livello di vita, o istituzioni da finanziare. Va fatta dopo i mercati regionali e prima di ogni nuova spesa a scelta dell'IA, perché oggi nessuna spesa a scelta avrebbe un effetto.

**Incertezze:** tre seed, un secolo, una sola leva provata.

**Il default resta:** politica base e orizzonte 240.

## 22. Stato Git finale

| Voce | Valore |
|---|---|
| Commit, branch | `68796ca`, main, invariati |
| Voci di `git status` | 261: 84 modificate, 177 non tracciate, 0 in stage |
| Differenza dalla 1.7 | Una voce in più: `tests/test_economy.cpp`, prima pulito, ora modificato dai sette test `Phase18FiscalRelief`. Gli altri file toccati erano già modificati (`src/sim/ai.cpp`, `src/sim/ai.hpp`) o non tracciati (`engine.*`, `lab.*`, `decision_telemetry.*`, `tests/test_simulation_lab.cpp`, `tools/simulation_lab/`, `docs/reports/simulation_lab/`) |
| Commit, push | Nessuno |
| Binari congelati | `tools/simulation_lab/bin/aeternum_sim_1_8.exe` aggiunto. Quelli delle fasi 1.2–1.7 sono intatti |

**File della fase:**
- **creati:** questo rapporto, le corse `runs/e18_*` e il confronto `reports/comparisons/policy_baseline_experimental_three_seeds/`;
- **modificati:** `src/sim/ai.hpp`, `src/sim/ai.cpp`, `src/sim/engine.hpp`, `src/sim/engine.cpp`, `src/sim/lab.hpp`, `src/sim/lab.cpp`, `src/sim/decision_telemetry.hpp`, `src/sim/decision_telemetry.cpp`, `tests/test_economy.cpp`, `tests/test_simulation_lab.cpp`, `tools/simulation_lab/horizon.js`, `tools/simulation_lab/README.md`, `tools/simulation_lab/runs/campaign.jsonl`.
