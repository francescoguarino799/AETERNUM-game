# AETERNUM — Audit del logoramento e della sostenibilità logistica (P1.2.6, 30 ottobre 2026)

Segue [MILITARY_LONG_RUN_REPORT.md](MILITARY_LONG_RUN_REPORT.md), problema **B1**: dopo P1.2.5 il
logoramento uccide da 5,7 a 7,6 volte più uomini delle battaglie, e la quota militare delle spese è
salita al 26,3 %.

- **«Osservato»:** letto dai report delle esecuzioni.
- **«Dedotto»:** ricavato dal codice o dai valori delle regole, non misurato direttamente.
- **Dati grezzi:** in `artifacts/military-p1.2.6/`:
  - `diagnosis/p125/` e `diagnosis/p124ai/`: 100 anni, codice P1.2.5 e la stessa simulazione con l'IA di P1.2.4;
  - `runs/`: dopo le correzioni di questa fase;
  - `summary.json`: riepilogo prodotto da `artifacts/military-p1.2/tools/analyze.js`.

## 1. In breve

1. **Due errori tecnici, corretti** (§5). Nessuno dei due spiega B1: insieme valgono circa l'1 % del logoramento.
   - **Rifornimenti a unità miste.** Il calcolo sommava tonnellate di grano e casse di armi: un esercito con tutto il grano restava al 95,2 %.
   - **Rifornimenti non aggiornati dopo la pace.** Un esercito tornato in casa dalla pace conservava per un mese i rifornimenti misurati in terra nemica.
2. **La causa di B1 è una sproporzione di scala tra le regole**, non un errore (§3).
   - Una provincia tipica (sviluppo 5) produce ogni mese grano in eccesso per **75 uomini**.
   - Un esercito in guerra in terra nemica ne conta in media 6.000–7.600.
   - Così l'88–94 % del logoramento nasce da «grano insufficiente in terra nemica», e il 44–54 % lo subiscono gli eserciti oltre i 10.000 uomini (P1.2.5 e P1.2.6).
3. **Nessun parametro di bilanciamento è stato toccato.** Al §7 le proposte, con effetto atteso, rischi e test.

## 2. Il percorso del logoramento (dal codice)

| Passo | Dove | Che cosa |
|---|---|---|
| 1 | `goods.cpp`, `markets_month` (mensile) | Per ogni provincia, gli uomini di **tutti** gli eserciti presenti chiedono `army_per_1000_men` di ogni bene (grano 10 t ogni 1.000 uomini, armi 0,5 casse) |
| 2 | `markets_month` | Gli eserciti requisiscono per primi, gratis, `min(scorta, domanda)`, prima della popolazione: una sola scorta per provincia, nessun doppio prelievo |
| 3 | `military.cpp`, `supply_of` (mensile, dopo i mercati) | Pieni (1000 ‰) in terra propria o di uno Stato con accesso; senza mercato, 500 ‰. Altrove, ottenuto ÷ chiesto per la provincia: tutti gli eserciti della provincia hanno la stessa quota |
| 4 | `supply_and_attrition`, stesso giorno | Ogni reggimento perde `floor(uomini × 5 % × (1 − rifornimenti))`. Niente perdite a rifornimenti pieni o in battaglia. Una volta al mese, qualunque sia il passo del calendario |
| 5 | idem | I reggimenti vuoti spariscono, gli eserciti vuoti sono distrutti, il comandante torna libero |

- **Ritirate:** un esercito in ritirata subisce il logoramento della provincia dove si trova alla chiusura del mese.
- **Assedi:** gli assedianti affamati avanzano più piano, da metà a piena velocità.
- **Pace:** è un sistema mensile e scatta dopo il logoramento dello stesso giorno (§5.2).
- **Rientro forzato (P1.2.3):** segue le regole normali, come richiesto.

Verifiche del rapporto militare a ogni chiusura del mese:
- 0 perdite fuori dalla chiusura del mese, in tutte le esecuzioni;
- sul codice P1.2.5 (diagnosi), 0–2 perdite fuori formula e 0–2 a rifornimenti pieni.

> **Correzione (P1.2.7).** Questo documento affermava «0 perdite a rifornimenti pieni» anche dopo le correzioni del §5. Non è vero, e la causa è un difetto dell'osservatore, non della regola.
> - **Il conteggio.** Nelle esecuzioni dopo P1.2.6 l'osservatore contava 23 perdite a 10 anni e 320 a 100 anni (seed 1444) «a rifornimenti pieni», con 1.100 e 14.723 uomini «non spiegati».
> - **La causa.** Le perdite del giorno della pace sono calcolate correttamente sui rifornimenti di prima della pace. Poi la correzione del §5.2 porta i rifornimenti a 1000 ‰, e l'osservatore, che leggeva il valore di fine giornata, le classificava come perdite a rifornimenti pieni.
> - **Effetto sulle cifre.** Il logoramento delle esecuzioni P1.2.6 riportato qui è quindi sottostimato di quegli uomini: 1.100 a 10 anni, 14.723 a 100 anni con seed 1444.
> - **Rimedio.** Da P1.2.7 l'osservatore usa i rifornimenti effettivamente usati per il logoramento (`GameState::supply_diagnostics`, `army:<id>`), e quei contatori tornano a 0 ([MILITARY_REGIONAL_SUPPLY.md](MILITARY_REGIONAL_SUPPLY.md)).

## 3. Diagnosi quantitativa (osservato, 100 anni)

Il rapporto militare ha ora una sezione `logistics`: per ogni esercito e ogni chiusura del mese, luogo, fonte della carenza, dimensione, sviluppo, guerra o pace, compagnia, uomini nella provincia, perdite. Il checksum non cambia con o senza la sezione.

### 3.1 Totali

| | IA P1.2.4, seed 1444 | IA P1.2.4, seed 7 | P1.2.5, seed 1444 | P1.2.5, seed 7 |
|---|---|---|---|---|
| Logoramento (uomini) | 610.147 | 799.286 | 837.332 | 1.084.708 |
| Battaglie (uomini persi) | 157.665 | 272.718 | 110.617 | 190.609 |
| Logoramento ÷ battaglie | 3,9 | 2,9 | 7,6 | 5,7 |
| Mesi-esercito in terra nemica | 2.208 | 3.061 | 2.586 | 3.395 |
| … di cui con rifornimenti pieni | 56 | 88 | 49 | 72 |
| Uomini medi per esercito in terra nemica | 5.448 | 5.013 | 6.308 | 6.022 |
| Esercito più grande (uomini) | 38.000 | 38.160 | 40.000 | 39.155 |

**Perché P1.2.5 ha più logoramento.** Con meno battaglie perse e meno marce sprecate, gli eserciti restano più grandi e passano più mesi in terra nemica. Ogni occupazione di una provincia aperta tiene l'esercito lì per 30 giorni, quindi su una chiusura del mese. È la conseguenza attesa di un'IA più efficace, non un difetto.

### 3.2 Dove (quota del logoramento, P1.2.5, seed 1444 / seed 7)

| Luogo | Fonte | Quota |
|---|---|---|
| terra nemica | grano insufficiente | **90,2 % / 87,9 %** |
| terra nemica | nessun grano | 2,2 / 1,7 |
| terra nemica | grano pieno, carenza solo per le armi (errore §5.1) | 0,0 / 0,0 (35 / 55 uomini) |
| terra di un altro Stato (rientro forzato, controlli di terzi) | grano insufficiente | 2,3 / 3,0 |
| provincia senza proprietario | grano insufficiente | 2,8 / 5,4 |
| terra propria | perdite del giorno della pace (§5.2) | 2,3 / 1,9 |
| terra con accesso | idem, alleanza nata dopo il calcolo | 0,1 / 0,0 |
| senza mercato | — | 0 |

### 3.3 Chi e quando (P1.2.5, seed 1444 / seed 7)

**Dimensione dell'esercito**
- oltre 10.000 uomini: 49,4 % / 44,5 % del logoramento, pur essendo meno del 6 % dei mesi-esercito;
- 6.000–9.999 uomini: 28,5 % / 28,7 %;
- sotto i 3.000 uomini: 6 %.

**Guerra o pace**
- in guerra: 95,3 % / 96,4 %;
- in pace: circa il 4 %, soprattutto eserciti in rientro o rimasti fermi in province senza proprietario.

**Compagnia**
- da soli nella provincia: 91,4 % / 94,2 %;
- più eserciti nella stessa provincia: 8,6 % / 5,8 %.

La concentrazione di più eserciti **non** è la causa: il problema è il singolo esercito grande.

**Sviluppo della provincia.** Lo sviluppo nel mondo va da 1 a 6 (mediana 5). Le province con sviluppo 1–4 pesano il 25–38 % delle perdite pur ospitando il 6–8 % dei mesi-esercito.

**Durata della carenza**
- per esercito, in media 0,6–0,9 mesi consecutivi;
- il 90 % degli eserciti non supera 1–2 mesi;
- il massimo è 40 mesi.

Dopo P1.2.3 la carenza prolungata non esiste più. Le perdite nascono da molti mesi brevi di eserciti grandi.

**Province con il deficit di grano più alto** (tonnellate chieste e non trovate in 100 anni, seed 1444):
- `kos_dakovica` 151.988;
- `mys_kelantan` 149.028;
- `alb_kukes` 103.663;
- `egy_al_bahr_al_ahmar` 100.348;
- `mda_causeni` 73.415.

Sono i teatri ricorrenti delle guerre ottomane nei Balcani, della Malacca, del Mar Rosso e della Moldavia.

### 3.4 La sproporzione (dedotto dalle regole e dai dati del mondo)

**Dati di partenza**

| Grandezza | Valore |
|---|---|
| Produzione di grano | 1,15 t al mese per punto di sviluppo (meno oltre i 55° di latitudine) |
| Consumo della popolazione | 1,0 t al mese per punto |
| Fabbisogno di un esercito | 10 t al mese ogni 1.000 uomini |
| Sviluppo delle province del mondo | mediana 5, massimo 6 |

**Eccedenza di una provincia di sviluppo 5**

| Fonte | Grano disponibile per l'esercito | Uomini che sfama |
|---|---|---|
| Solo il surplus mensile | 0,75 t | **75** |
| Il primo mese, con tre mesi di produzione in magazzino (il massimo all'avvio) | circa 18 t | **circa 1.800** |

**Conseguenza.** Un esercito di 6.000 uomini riceve circa il 30 % il primo mese e l'1–2 % dopo. Perde quindi il 3,5–5 % degli uomini ogni mese che passa in terra nemica: lo osservato coincide. Nessuna dimensione d'esercito che l'IA usa davvero può vivere sul posto.

## 4. Audit dei rifornimenti: esiti delle verifiche

| Verifica | Esito |
|---|---|
| La disponibilità di grano è condivisa correttamente? | **Sì.** Una scorta per provincia, una quota uguale per tutti gli eserciti presenti |
| Più eserciti possono consumare più grano del disponibile? | **No.** La requisizione è `min(scorta, domanda totale)`, una sola volta |
| Il consumo militare è coerente con gli uomini? | **Sì**, 10 t ogni 1.000 uomini al mese. È la scala rispetto alla produzione a essere sproporzionata (§3.4) |
| I mercati senza grano penalizzano troppo? | No grano: 1–2 % del logoramento. Le province prive di mercato non compaiono |
| Le province senza proprietario sono gestite correttamente? | **La regola sì**: niente produzione, niente grano, nessuna linea di rifornimento. Il 2,8–5,4 % viene però da un comportamento dell'IA: eserciti di TIU e MUS fermi per mesi, in guerra, nei deserti del Kuwait (`kwt_al_ahmadi`), senza bersagli a portata (§7, proposta 4) |
| La pace aggiorna tempestivamente i rifornimenti? | **No → corretto** (§5.2) |
| Territori propri, alleati e nemici sono distinti? | **Sì.** In terra propria o alleata i rifornimenti sono sempre pieni al momento del calcolo |
| I beni dei rifornimenti sono sommati correttamente? | **No → corretto** (§5.1) |
| Gli eserciti propri requisiscono grano anche in casa? | Sì, gratis, prima della popolazione. Non incide sul logoramento, ma sottrae grano alla popolazione: è un effetto economico da valutare in una fase economica, non cambiato |

## 5. Errori tecnici corretti

### 5.1 Rifornimenti calcolati sommando unità diverse
- **Causa:** `supply_of` sommava `troops` e `requisitioned` di **tutti** i beni chiesti dagli eserciti: grano in tonnellate e armi in casse. Le armi si producono solo nelle città, quindi altrove non si trovano mai.
- **Effetto:** un esercito con tutto il grano restava a `10 ÷ 10,5` = 952 ‰ e perdeva uomini ogni mese.
- **Contrasto con la regola:** `docs/military.md` dice che i rifornimenti sono il grano.
- **Correzione:**
  - `MilitaryRules::supply.goods`, in `military.json` → `supply.goods`, valore predefinito `["grain"]`;
  - si contano solo questi beni, ognuno nella propria unità;
  - le armi restano domanda economica, invariata.
- **Effetto sulle perdite:** trascurabile, perché gli eserciti con tutto il grano sono rari. I mesi in terra nemica con rifornimenti pieni passano però da 2–72 a 29–188.
- **Test:** `Logistics.SupplyIsGrainOnly`. Con il codice vecchio dava 952 ‰ e 2 uomini persi.

### 5.2 Rifornimenti non aggiornati dopo la pace
- **Causa:** il primo del mese il logoramento (sistemi militari) precede la pace (diplomazia).
  - La perdita del giorno è legittima: l'esercito era ancora in terra nemica.
  - Ma il valore dei rifornimenti restava quello di terra nemica per tutto il mese successivo, in una provincia ormai propria, contro la regola documentata.
- **Correzione:** `make_peace` porta subito a 1000 ‰ i rifornimenti degli eserciti che stanno in una provincia tenuta dal proprio Stato.
- **Test:** `Logistics.ThePeaceGivesFullSupplyAtHome`. Con il codice vecchio restava a 167 ‰. L'esercito rimasto in terra ex-nemica conserva invece il valore misurato.
- **Effetto osservato:** `short_in_friendly_land` passa da 4–54 a 0–5. I casi residui sono alleanze nate dopo il calcolo, nello stesso giorno, con 76–602 uomini persi in 100 anni.

## 6. Prima e dopo (P1.2.5 → P1.2.6)

| | 10 anni, seed 1444 | 10 anni, seed 7 | 100 anni, seed 1444 | 100 anni, seed 7 |
|---|---|---|---|---|
| Logoramento | 99.269 → 97.954 | 132.881 → 131.633 | 837.332 → 712.283 | 1.084.708 → 1.115.960 |
| Logoramento ÷ battaglie | 4,28 → 4,22 | 4,05 → 4,00 | 7,57 → 7,83 | 5,69 → 7,06 |
| Logoramento in terra propria | 1.100 → 0 | 965 → 0 | 19.628 → 0 | 20.814 → 0 |
| Mesi-esercito in carenza | 458 → 427 | 716 → 676 | 2.736 → 2.289 | 3.751 → 3.602 |
| Quota militare delle spese | 25,6 % → 25,6 % | 25,7 % → 25,7 % | 26,3 % → 25,3 % | 26,3 % → 24,8 % |
| Tesorerie negative, bancarotte | 0 → 0 | 0 → 0 | 0 → 0 | 0 → 0 |

- **A 10 anni** le partite sono quasi identiche: guerre, battaglie e assedi coincidono, e la differenza è l'effetto netto delle correzioni (circa −1 % di logoramento).
- **A 100 anni** le storie divergono. Le differenze, per esempio −15 % con seed 1444 e +3 % con seed 7, non sono attribuibili alle correzioni: dipendono da guerre diverse.
- **L'IA continua a fare campagne.** A 100 anni, P1.2.5 → P1.2.6:

  | | Seed 1444 | Seed 7 |
  |---|---|---|
  | Guerre | 120 → 111 | 136 → 144 |
  | Province occupate | 1.241 → 1.084 | 1.568 → 1.724 |
  | Capitali prese | 25 → 42 | 59 → 36 |

  Nessun calo dovuto a un'IA passiva.

## 7. Problemi di bilanciamento aperti: proposte (non applicate)

### Proposta 1 — Requisizione dal mercato dell'area, non solo dalla provincia
1. **Causa.** L'esercito vive della sola scorta della provincia in cui si trova (§3.4).
2. **Modifica.** In terra non amica la requisizione attinge, dopo la provincia, alle scorte delle province **dello stesso mercato** (gruppo commerciale già esistente). Resta gratuita e precede comunque la popolazione, entro un tetto: per esempio il surplus del mercato.
3. **Effetto previsto.** Gli eserciti di medie dimensioni (3.000–6.000 uomini) diventano sostenibili per qualche mese nei mercati ricchi, e restano affamati in quelli poveri.
4. **Rischi.**
   - Carestie artificiali nelle province vicine, con effetti economici: sottrae grano alla popolazione e alle esportazioni.
   - Va misurata insieme all'economia, con il rapporto sul denaro.
5. **Test.**
   - Conservazione delle merci (`--check`).
   - Un esercito in un mercato ricco è rifornito, in uno povero no.
   - Nessun doppio prelievo tra più eserciti dello stesso mercato.

### Proposta 2 — Ritarare la scala: logoramento massimo o domanda di grano
1. **Causa.** Il 5 % al mese senza rifornimenti, applicato a eserciti che non trovano mai grano, rende il logoramento la prima voce di perdita in ogni guerra.
2. **Modifica (una delle due).**
   - Abbassare `attrition_monthly_at_no_supply`, per esempio al 2–3 %.
   - Oppure ridurre `army_per_1000_men` del grano. Ma 10 t ogni 1.000 uomini è già sotto un consumo storico plausibile (circa 1 kg al giorno a testa, cioè circa 30 t), mentre la produzione per punto di sviluppo è molto astratta.
3. **Effetto previsto.** Il rapporto logoramento ÷ battaglie scende verso 2–3.
4. **Rischi.**
   - Si perde l'incentivo a non tenere eserciti enormi in terra nemica.
   - Un intervento solo numerico copre il problema di scala senza risolverlo.
5. **Test.** Formula del logoramento (`AnArmyCanWasteAwayCleanly`, `FriendlyLandsFeedForeignLandsWear`) e simulazioni centenarie con lo stesso protocollo.

### Proposta 3 — L'IA dimensiona l'esercito in terra nemica (P1.3)
1. **Causa.** L'IA unisce sempre tutti gli eserciti che si trovano insieme e marcia con un unico esercito grande. Più della metà del logoramento è di eserciti oltre i 10.000 uomini.
2. **Modifica.**
   - Prima di entrare in terra nemica, l'IA divide l'esercito in corpi da `n` uomini, tanti quanti la provincia bersaglio può sfamare per qualche mese.
   - Oppure sceglie bersagli in province o mercati più ricchi.
   - Riunione per gli assedi e le battaglie, come in P1.2.5.
3. **Effetto previsto.** Meno perdite senza cambiare le regole.
4. **Rischi.**
   - Corpi piccoli perdono le battaglie.
   - Va bilanciato con il confronto di forza di P1.2.5, che oggi vale solo per le capitali.
5. **Test.** Scenari dell'IA come in `test_ai_capitals.cpp`, più simulazioni.

### Proposta 4 — L'IA non lascia eserciti fermi in terre senza rifornimenti
1. **Causa.** In guerra e senza bersagli a portata, l'IA lascia l'esercito dove si trova, anche in un deserto senza proprietario (`kwt_al_ahmadi`, 2,8–5,4 % del logoramento).
2. **Modifica.** In guerra, un esercito senza bersaglio e in carenza torna verso la terra propria più vicina, oppure verso un mercato amico.
3. **Effetto previsto.** Sparisce quasi tutto il logoramento in province senza proprietario.
4. **Rischi.** Eserciti che si ritirano mentre servirebbero a coprire una frontiera: andrebbero tenuti a distanza di intervento.
5. **Test.**
   - Un esercito in un deserto senza bersagli rientra.
   - Uno con un bersaglio resta.

### Proposta 5 — Ordine pace / rifornimenti per le alleanze (minore)
I 76–602 uomini residui in terra «con accesso» nascono da alleanze concluse il primo del mese dopo il calcolo. Si potrebbe estendere l'aggiornamento immediato del §5.2 alla nascita di un'alleanza. È un effetto trascurabile; lo segnalo per completezza.

Le proposte 1 e 2 sono di **bilanciamento** e chiedono una scelta di progetto. Le proposte 3 e 4 riguardano l'**IA**. Nessuna è stata applicata.

## 8. Test e simulazioni

- **Test nuovi:** `tests/test_logistics.cpp`, 2 test. Entrambi falliscono con il codice di prima e passano con la correzione.
- **Test aggiornato:** `Supply.AbroadItIsWhatTheProvinceCanGive`. Calcolava l'atteso sommando tutti i beni; ora conta solo il grano, e verifica che le armi siano chieste ma non contate.
- **Suite:** ci 689/689, release 689/689.
- **Simulazioni dopo le correzioni** (`artifacts/military-p1.2.6/runs/`): seed 1444 e 7, 10, 50 e 100 anni, con `--check`, `--report` e `--military-report`, più un roundtrip a 50 anni nella prova da 100.
  - Invarianti: 0 violazioni.
  - Checksum del roundtrip identici a quelli della prova continua: `184c804ff85e0d56` (seed 1444) e `bd1c315b3232ea3b` (seed 7).
  - Rientro forzato: 0 spostamenti non consentiti.
  - Assedi: 0 marce contro difensori più forti.
- **Diagnosi** (`diagnosis/`):
  - `aeternum_sim` di P1.2.5 e una copia con l'IA di P1.2.4, verificate contro i checksum noti a 10 anni;
  - 100 anni per seed, con `--check`: 0 violazioni;
  - checksum identici a quelli delle esecuzioni P1.2.4 e P1.2.5 (`8a9b66d1…`, `c6279c2a…`, `8f0cc118…`, `cd699dbf…`).

### Limiti della misura
- Il luogo è quello di fine giornata: il primo del mese una pace o un'alleanza lo cambiano dopo il calcolo, ed è proprio ciò che ha rivelato l'errore del §5.2.
- Le tonnellate per provincia sono somme mensili della domanda degli eserciti, non scorte.
- A 100 anni le storie divergono: il confronto netto delle correzioni è quello a 10 anni.
