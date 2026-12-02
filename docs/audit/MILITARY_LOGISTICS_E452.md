# E4.5.2: logistica, assedi e decisioni dell'IA alla prova di dati e strumenti esterni

Questo rapporto dice dove e perché gli eserciti muoiono di fame, che cosa è stato corretto e che cosa non si può correggere in questa fase. **La fame totale non è scesa:** l'aumento di E4.5.1 è dimostrato come tempo di esposizione, non come errore di calcolo, e il limite vero è una sproporzione di scala tra razioni e produzione, che richiede una fase dedicata.

Tabelle complete in [docs/reports/logistics/](../reports/logistics/) e [docs/reports/war/](../reports/war/). Per replicare: [tools/validation/README.md](../../tools/validation/README.md). Fonti: [registro](../validation/OPEN_SOURCE_REGISTER.md).

## Stato dei dati

| Categoria | Cosa comprende qui |
|---|---|
| Dati storici verificati | Nessuno. |
| Stime scientifiche | Nessuna usata. HYDE 3.3 è valutato, non importato. |
| Dati derivati | Nessuno entrato nel gioco. |
| Parametri di bilanciamento | I valori del punto 15 e tutti quelli preesistenti di fame e assedi. |
| Ipotesi | Che la scala del grano sia sbagliata di ordini di grandezza. È un'inferenza da questi numeri, non una misura contro dati storici. |
| Risultati sperimentali | Tutti i numeri delle simulazioni e delle analisi esterne. |

Nessuna di queste meccaniche è dichiarata storicamente realistica perché supera i test.

## 1. Baseline del repository

Verificata prima di ogni intervento: ultimo commit `68796ca`; 234 voci, 79 modificate e 155 non tracciate; niente in stage; formato di salvataggio 26. I 1202 test e il determinismo sono stati ripetuti alla fine sulle suite ampliate.

## 2. Problemi individuati

| Problema | Natura | Esito |
|---|---|---|
| Aumento della fame di E4.5.1 | Più esposizione: 88% su 20 anni, 92% su 50 | Nessun errore da correggere |
| Doppio conteggio | Cercato | Assente: registro e rapporto coincidono in ogni corsa |
| Grano rispetto alle razioni | Sproporzione di scala | **Aperto**, richiede una fase propria |
| `in_supply_lines` | **Difetto:** diceva «rifornito» in terra appena conquistata | Corretto per le decisioni dell'IA |
| Valore degli assedi | **Difetto:** tutti gli inizi misurati al limite massimo di perdite | Corretto |
| Guerre senza possibilità di combattere | **Difetto dell'IA:** dichiarava guerre che non poteva condurre | Corretto |
| Opinione dei sudditi | **Difetto:** il legame alza l'opinione, che impediva di volersene andare | Corretto |
| Calcolo mensile a fotografia | Sospetto | Misurato, nessuna distorsione nel totale, non toccato |
| Limite dello stesso mercato per foraggiare | Sospetto | OR-Tools: quasi irrilevante, non toccato |

## 3. Analisi delle perdite per fame

La perdita mensile è `attrition_monthly × (1 − rifornimento)`, cioè al massimo 5% al mese, applicata una sola volta alla chiusura del mese.

**Dove avviene (E4.5.1, 20 anni, 10 seed, media per corsa)**

| Territorio e attività | Milioni di uomini-giorno | Fame | Per 1000 uomini-giorno | Rifornimento medio |
|---|---:|---:|---:|---:|
| Nemico, occupazione in corso | 65,9 | 78.045 | 1,18 | 29% |
| Conquistato, fermi | 38,3 | 63.551 | 1,66 | 21% |
| Nemico, assedio | 13,6 | 17.856 | 1,31 | 15% |
| Conquistato, quartieri | 3,3 | 5088 | 1,53 | 4% |
| Conquistato, marcia | 10,6 | 2684 | 0,25 | 33% |
| Neutrale, marcia | 2,6 | 1998 | 0,78 | 15% |
| Nemico, marcia | 2,6 | 1844 | 0,70 | 30% |
| Nazionale, tutte le attività | 1435 | 0 | 0 | 100% per regola |

**Scomposizione richiesta, E4.5 → E4.5.1 (20 anni)**

| Voce del brief | Variazione, uomini per corsa |
|---|---:|
| A. Più tempo in terra nemica o conquistata | +58.878 |
| B. Più esposizione in marcia | +1800 |
| C. Più assedi | +7341 |
| D. Tasso diverso, cioè modello di approvvigionamento | +8885 |
| E. Duplicazioni o errori di calcolo | 0 trovati |
| Altro, esposizione | −359 |
| **Totale** | **+76.545** |

Il totale viene dalla somma delle categorie, 96.620 → 173.164. Il rapporto militare ne mostra poco meno (93.554 → 168.553), perché attribuisce alla battaglia le perdite di un giorno con combattimento.

**Risposte alle verifiche del brief**

| Domanda | Risposta |
|---|---|
| Le scorte vengono consumate? | Sì: requisite prima della popolazione, foraggio e provviste escono dalle scorte |
| Il grano è coerente con la dimensione dell'esercito? | **No.** Una provincia mediana produce 3,45 t al mese, un esercito da 5000 uomini ne chiede 50 |
| Il rifornimento nazionale è pieno senza consumo fisico? | **In parte.** Consuma ciò che c'è, ma il 75% del grano chiesto non esiste e il rifornimento resta pieno |
| Le province occupate sono gestite bene? | Il rifornimento sì, ma l'IA le credeva coperte dalle linee: difetto corretto |
| La fame è calcolata due volte? | No |
| Fame, clima e battaglie si sovrappongono? | No come perdite. Un esercito affamato è più vulnerabile al freddo: effetto voluto di E4.3. Chi combatte non paga la fame quel mese |
| Divisioni e fusioni alterano le risorse? | No, salvo arrotondamenti entro pochi uomini: testato |
| Le preparazioni di E4.4 interagiscono bene? | Sì: le provviste coprono ciò che manca e vengono consumate; coprono però solo l'11–14% del fabbisogno |
| Il calcolo a fine mese distorce? | Non nel totale: uomini-giorno addebitati e reali coincidono (rapporto 1,00–1,01). Il 7–8% dei mesi riguarda singoli soggiorni brevi |

**La scala.** Nel mondo a un anno dall'inizio (seed 1444) si producono 11.421 t di grano al mese, e i 190.725 soldati ne chiederebbero 1907: il **17% della produzione mondiale**. Per questo un esercito fuori casa resta quasi sempre al 15–30% di rifornimento, qualunque provincia attraversi. La fame è proporzionata al grano che manca, ma il grano manca quasi sempre.

## 4. Confronto E4.5, E4.5.1, E4.5.2

20 anni, 10 seed, media per corsa. Tra parentesi i seed in aumento e in calo rispetto a E4.5.1.

| Misura | E4.5 | E4.5.1 | E4.5.2 |
|---|---:|---:|---:|
| Perdite per fame | 93.554 | 168.553 | 168.547 (4/6) |
| Perdite in battaglia | 37.104 | 66.470 | 70.429 (8/2) |
| Perdite per clima | 3392 | 4696 | **6911** (10/0) |
| Mesi in terra nemica | 329 | 605 | 538 (4/6) |
| Province occupate | 189 | 307 | 262 (2/8) |
| Assedi vinti | 7,8 | 11,6 | 11,7 (6/3) |
| Guerre iniziate | 31,8 | 30,6 | 27,9 (2/8) |
| Uomini in armi, media | 222.241 | 217.243 | 216.816 (4/6) |
| Reddito, d.c./mese | 854 | 849 | 850 (6/4) |
| Bancarotte a fine corsa | 0 | 0 | 0 |

**50 anni, 5 seed:** fame 191.161 / 325.848 / **357.863**, con deviazione tra seed di 82.324; battaglia 79.746 / 126.896 / 153.994; clima 6990 / 8952 / 14.831; bancarotte 0.

**Effetti delle correzioni sulla fame.** Il tasso nei gruppi fermi sale (1,36 → 1,48) e l'esposizione scende: si compensano. Gli eserciti non svernano più in terra conquistata dove morivano di fame, e il freddo costa di più: è uno scambio, non un guadagno netto. La prima versione delle correzioni riduceva la fame del 5,5%; quel risultato è sparito correggendo il difetto delle linee, e non è stato inseguito.

## 5. Analisi degli assedi

**Che cosa non andava.** La previsione era corretta: indicava la fame fin dal primo mese in 54 inizi su 55, come accade davvero. Il criterio di decisione non lo era: il valore di una capitale era calcolato sul regno nemico, quindi per un piccolo nemico valeva sempre tutto, e **55 inizi su 55 accettavano perdite fino all'80%**. Anche la base del 25% accettata per qualsiasi luogo pesava. La fame ha inoltre un tetto del 5% al mese, quindi un collasso è impossibile su tempi brevi.

| Domanda dell'audit | Risposta |
|---|---|
| Previsione calcolata dopo la decisione? | No, prima |
| Limiti troppo permissivi? | **Sì, era la causa** |
| Scorte quasi sempre sufficienti? | No, quasi mai |
| Il rifornimento nazionale impedisce le crisi? | Non qui: gli assedi sono in terra nemica |
| Il clima pesa troppo poco? | Pesa nella previsione, ma il controllo stagionale di E4.4 ferma prima le campagne |
| La fatica conta? | Sì, sul ritmo |
| Una regola prioritaria la ignora? | No: agisce dopo il controllo su uomini e difensori, che scarta molti casi prima |

**Correzione.** Il valore è ora rispetto al regno di chi assedia; la base scende al 10%. Nessuna regola di calendario, soglia di scorte o limite di giorni.

| Decisioni per corsa | E4.5.1 (3 seed) | E4.5.2, 20 anni | E4.5.2, 50 anni |
|---|---:|---:|---:|
| Inizio approvato | 18,3 | 19,3 | 29,6 |
| Cambio di obiettivo | 0 | 1,4 | 7,8 |
| Attesa di una stagione migliore | 0 | 1,3 | 1,0 |
| Interruzione di un assedio in corso | 0 | 0 | 0,2 |
| Inizi con limite massimo | 100% | 17% | 18% |

A 20 anni circa il 12% delle decisioni di inizio cambia, a 50 anni circa il 23%, senza perdere assedi vinti. Sono valutazioni mensili, non assedi distinti: lo stesso caso può ripetersi. Le interruzioni restano rare e la previsione conta ancora poco rispetto al controllo su uomini e difensori (14,2 scoraggiati per corsa). Ogni decisione è registrata nel rapporto, con scorte, durata, perdite, collasso, guarnigione, valore e motivo.

## 6. Comportamento delle guerre inattive

La regola resta. Ciò che è cambiato è che cosa conta come attività (una marcia contro l'altro, la ricostituzione dell'esercito) e che l'IA non dichiara più guerre impossibili.

| Causa, per corsa (20 anni) | E4.5.1 | E4.5.2 |
|---|---:|---:|
| Nessuno ha uomini (scenario) | 3,0 | 3,0 |
| Stato con armi che non si muove (scenario) | 1,0 | 1,0 |
| Stato senza terra o irraggiungibile (scenario) | 1,0 | 1,0 |
| Nata in partita: mura che non può chiudere | 2,2 | 0,6 |
| Nata in partita: poteva marciare e non l'ha fatto | 2,5 | 0,5 |
| Nata in partita: irraggiungibile | 0,1 | 0 |
| **Totale** | **9,8 (23% delle guerre)** | **6,1 (15%)** |

Quattro quinti di ciò che resta sono le guerre del dataset del 1444 tra Stati che non possono combatterle. Nate in partita ne restano 1,1 per corsa.

Le categorie del brief: occupazioni e assedi attivi non finiscono mai per inattività; chi ricostituisce e chi marcia non è inattivo. La ricostituzione conta solo sotto il 25% della capacità, perché a guerra in corso l'IA recluta sempre.

## 7. Comportamento diplomatico dell'IA

| Evento | E4.5.1 | E4.5.2, 20 anni | E4.5.2, 50 anni | Perché |
|---|---:|---:|---:|---|
| Dichiarazioni d'indipendenza | 0 | 0,6 | 1,2 | Opinione corretta; il 98% delle valutazioni resta «troppo debole», ed è giusto |
| Guerre dinastiche | 0 | 0,1 | 0,6 | Rivendicazione vista 81 volte, bloccata soprattutto da alleanze (38,7) e patti (5,3) |
| Contese aperte | 2,5 | 2,4 | 3,0 | Si spengono quasi tutte |
| Abdicazioni forzate | 1,6 | 1,9 | 2,0 | |
| **Guerre civili** | **0** | **0** | **0** | La forza della corona supera di solito la pressione. Non forzate |
| **Pretendenti vittoriosi** | **0** | **0** | **0** | Conseguenza del precedente |
| Annessioni e incorporazioni | 0 | 0 | 0 | L'IA non le usa, per scelta: toglierebbero molti Stati, con effetti non misurati |

Le guerre impossibili evitate sono 203,7 valutazioni per corsa: la stessa coppia può ripetersi ogni trimestre.

## 8. Risorse open source esaminate

NetworkX, OR-Tools, HYDE, il dataset di Levy e UCDP. Dettagli nel [registro](../validation/OPEN_SOURCE_REGISTER.md).

## 9. Licenze verificate e non verificate

| Risorsa | Licenza | Come è stata verificata | Stato |
|---|---|---|---|
| NetworkX 3.6.1 | BSD 3-Clause | File di licenza del progetto e PyPI | Verificata |
| OR-Tools 9.15.6755 | Apache 2.0 | File di licenza del progetto e PyPI | Verificata |
| HYDE 3.3 | CC BY 4.0 | Metadati DataCite del DOI | Verificata dai metadati; pagina del repository non letta |
| UCDP | CC BY 4.0 | Pagina ufficiale | Verificata; escluso per periodo |
| Levy, ICPSR 9955 | **Nessuna indicata** | Metadati DataCite vuoti; pagina ICPSR inaccessibile | **Non verificata** |

Nessun dataset è entrato nei file del gioco.

## 10. Prototipi realizzati

| Strumento | Cosa fa |
|---|---|
| `aeternum_sim run --logistics-report`, `--logistics-snapshots`, `--logistics-graph` | Esportazioni in sola lettura, neutre sul checksum |
| `tools/validation/hunger_report.py` | Fame per categoria e scomposizione esposizione/tasso |
| `tools/validation/logistics_network.py` | Linee di rifornimento con NetworkX |
| `tools/validation/supply_flow.py` | Flusso ottimo di grano con OR-Tools |
| `tools/validation/test_tools.py` | 14 test degli strumenti |

Python, NetworkX e OR-Tools restano in `.toolchain/python`, ignorata da Git. Il gioco non ne dipende.

## 11. Risultati delle analisi NetworkX

| Misura (seed 1444 e 7, 20 istantanee annuali) | Valore |
|---|---|
| Distanze identiche al motore | 200 su 200, in entrambi i seed |
| Grafo | 2934 province, 7103 collegamenti, 189 componenti, 152 province isolate |
| Colli di bottiglia | 71 ponti, 64 province di articolazione |
| Eserciti fuori dalle proprie terre | 61 e 83 |
| Tagliati fuori dalle proprie terre | 10 e 14 (17% circa) |
| A una sola provincia dal taglio | 8 e 17 |
| Giorni medi da casa | 14,3 e 13,8 |

**Il risultato più utile:** il rifornimento di chi è tagliato fuori e di chi è collegato è praticamente uguale (366 contro 384‰ e 503 contro 454‰). **Nel motore la linea di collegamento non cambia ciò che un esercito mangia.** Le 152 province isolate spiegano i casi irraggiungibili: non ci sono flotte.

## 12. Risultati del confronto OR-Tools

| Grano al mese, somma delle istantanee | Seed 1444 | Seed 7 |
|---|---:|---:|
| Chiesto dagli eserciti affamati | 3001 t | 3088 t |
| Ottimo con il limite dello stesso mercato | 31 t (1,0%) | 29 t (0,9%) |
| Ottimo senza quel limite | 39 t (1,3%) | 41 t (1,3%) |

Anche un pianificatore perfetto consegnerebbe l'1,3% di ciò che serve. Il limite del mercato pesa pochissimo, quindi non è stato toccato; **nessuna ottimizzazione logistica può risolvere il problema**. La causa è la quantità di grano. L'istantanea legge le scorte dopo le requisizioni del mese, quindi è un limite prudente, e la capacità delle strade è ignorata per mancanza di dati.

Esempio del brief, 10.000 unità con rischio incluso: le tre vie insieme ne consegnano 8150; la migliore da sola 4200.

## 13. Valutazione di HYDE 3.3

| Aspetto | Esito |
|---|---|
| Licenza del rilascio originale | CC BY 4.0, da metadati DataCite (DOI `10.24416/UU01-94FNH0`) |
| Open source e uso commerciale | Consentiti dalla licenza, con attribuzione |
| Redistribuzione di dati derivati | Consentita dalla licenza, con attribuzione e indicazione delle modifiche |
| Versione | 3.3 è superata: il progetto elenca 3.4 e 3.5 |
| Dimensioni | **Non verificate:** il repository Yoda blocca l'accesso automatico con un controllo anti-bot, non aggirato |
| Scaricamento | Nessuno |

**Utilità.** HYDE è il candidato giusto per la sproporzione del punto 3: popolazione e terra coltivata per provincia darebbero un ordine di grandezza indipendente di quanto cibo esiste. Non dà però produzione di grano, scorte né uomini reclutabili.

**Proposta, per una fase dedicata:** scaricare a mano un intervallo limitato, confrontare alcune province europee con il gioco e decidere se ridefinire la scala di produzione o di razione. Non è stato fatto l'esperimento perché senza dimensioni note e senza download manuale non era giustificato.

## 14. Dati storici effettivamente utilizzati

**Nessuno.** Il dataset di Levy non è stato consultato: ICPSR nega l'accesso automatico (403) e dai risultati di ricerca risulta distribuito agli istituti membri. La sua struttura è nota solo dai metadati.

## 15. Nuovi parametri e motivazioni

Tutti di bilanciamento, provvisori, non storici. Nessun parametro di fame è stato toccato.

| Parametro | Valore | Motivo |
|---|---|---|
| `war.refined` | true | Con `--without-e452` si riproduce E4.5.1 |
| `war.siege_ai_base_loss` | da 0,25 a **0,10** | Ciò che un assedio può costare deve dipendere dal valore del luogo |
| `war.ai_withdraw_days` | 45 | Un esercito inattivo e affamato torna alle proprie linee entro questa marcia |
| `war.idle_rebuild_share` | 0,25 | Sotto questa quota, con reggimenti in addestramento, uno Stato sta ricostituendo |
| `diplomacy.ai.independence_max_opinion` | 0 | Si valuta l'opinione senza il bonus del legame stesso |

Cambiano anche, senza nuovi parametri: il denominatore del valore d'assedio, le guerre non dichiarabili se non conducibili, e `fed_by_supply_lines`.

## 16. File modificati

- **Nuovi:** `src/sim/logistics_stats.hpp`, `src/sim/logistics_stats.cpp`, `tests/test_war452.cpp`, `tools/validation/` (README e 5 file), `scripts/setup_validation_env.ps1`, `docs/audit/MILITARY_LOGISTICS_E452.md`, `docs/validation/OPEN_SOURCE_REGISTER.md`, `docs/reports/logistics/`, `docs/reports/war/durate-20-anni-10-seed-e452.md`, `docs/reports/war/durate-50-anni-5-seed-e452.md`.
- **Simulazione (`src/sim/`):** `ai.hpp`, `ai.cpp`, `diplomacy.hpp`, `diplomacy.cpp`, `military.hpp`, `military.cpp`, `simulation.hpp`, `war_goals.hpp`, `war_goals.cpp`, `war_peace.hpp`, `war_peace.cpp`, `war_rules.hpp`, `war_rules.cpp`, `war_stats.hpp`, `war_stats.cpp`, `main.cpp`.
- **Build e dati:** `src/CMakeLists.txt`, `tests/CMakeLists.txt`, `data/rules/military.json`, `data/rules/diplomacy.json`.
- **Documenti:** `docs/military.md`, `docs/environment.md`.

## 17. Test aggiunti

41 test C++ in `tests/test_war452.cpp` (fame, IA e fame, decisioni d'assedio, guerre inattive, opportunità dell'IA, regressioni) e 14 test Python degli strumenti. Nessun test esistente è stato modificato in questa fase.

**Difetti trovati dai test durante la fase:** il difetto delle linee di rifornimento; due errori nei miei strumenti (bilanciamento del flusso sempre a zero e ordine non riproducibile dei risultati).

## 18. Risultati CI e Release

Ogni suite eseguita da sola, senza filtri.

| Suite | Superati | Falliti | Saltati |
|---|---:|---:|---:|
| CI | 1243 | 0 | 0 |
| Release | 1243 | 0 | 0 |
| Release senza GRIB | 1242 | 0 | 1 (`Grib.ReadsARealEra5FileWhenOneIsGiven`) |
| Strumenti Python | 14 | 0 | 0 |

`aeternum_validate`: 0 errori, 1 avviso.

## 19. Risultati delle simulazioni multi-seed

| Verifica | Esito |
|---|---|
| Corse | 10 seed a 20 anni, 5 seed a 50 anni, per E4.5, E4.5.1, E4.5.2 |
| Invarianti | 0 violazioni |
| `--without-war` | Identico a E4.4.1, 10 seed |
| `--without-e451` | Identico a E4.5, 10 seed |
| `--without-e452` | Identico a E4.5.1, 10 seed |
| `--distance-only`, 5 anni | `4b79cfb8bfdf86b8`, invariato |
| Determinismo | Due corse identiche: seed 1444 `a6ca756fb81bacec`, seed 7 `66b07391c694ff43` |
| Strumenti esterni | Stesso risultato a ogni esecuzione |

**Durate (conflitti, 20 anni).** Non erano un obiettivo e nessun valore è stato scelto per esse.

| | Media | Mediana | ≤12 mesi | >5 anni |
|---|---:|---:|---:|---:|
| E4.5 | 2,08 | 1,17 | 13% | 0% |
| E4.5.1 | 1,79 | 1,16 | 39% | 5% |
| E4.5.2 | 1,70 | 1,16 | 36% | 2% |

Le guerre lunghe si accorciano: coalizioni, mediana da 4,42 a 3,50 anni; la guerra Ungheria-Ottomani da 6,83 a 4,58. È un effetto da tenere d'occhio.

## 20. Compatibilità dei salvataggi

Il formato resta 26: nessun dato nuovo da salvare. Salva e ricarica identico al giorno 400 (seed 1444) e al giorno 900 (seed 7).

## 21. Problemi ancora aperti

1. **Scala del grano:** causa principale della fame, da affrontare in una fase propria.
2. **Linee di rifornimento senza effetto sul cibo:** tagliare un esercito fuori non cambia ciò che mangia.
3. **Clima +47%** rispetto a E4.5.1, in tutti i 10 seed: effetto del ritiro dai quartieri in terra conquistata.
4. **50 anni:** fame +10% su E4.5.1, con grande dispersione tra seed.
5. **Rifornimento nazionale pieno per regola** anche dove il grano non c'è.
6. **Guerre civili e pretendenti vittoriosi** mai avvenuti nel mondo; verificati solo dai test.
7. **Alleanze e rivendicazioni dinastiche:** un'alleanza blocca quasi sempre la guerra per il trono.
8. **Previsione di Timbuktu a 540 giorni:** alcuni blocchi risultano esattamente al limite dell'orizzonte; da capire.
9. **Interfaccia:** ancora non verificata nel gioco grafico.

## 22. Stato finale di Git

243 voci: 80 file modificati e 163 non tracciati, nessuno in stage. Ultimo commit `68796ca`. Nessun commit o push, nessun comando distruttivo, nessun file preesistente cancellato. Gioco grafico mai avviato, nessun processo rimasto attivo.
