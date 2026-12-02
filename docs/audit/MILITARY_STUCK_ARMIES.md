# AETERNUM — Eserciti bloccati, senza obiettivi e senza rientro (P1.2.8, 30 ottobre 2026)

Segue [MILITARY_REGIONAL_SUPPLY.md](MILITARY_REGIONAL_SUPPLY.md), §8.5: con il seed 7, a 100 anni, gli eserciti in rientro forzato **senza via** hanno accumulato 2.695 giorni-esercito, con un'attesa fino a 2.155 giorni.

- **Dati:** `artifacts/military-p1.2.8/`:
  - `diagnosis/`: il comportamento di P1.2.7 con l'osservatore nuovo;
  - `runs/`: 10, 50 e 100 anni, seed 1444 e 7, dopo le modifiche;
  - `summary.json`.
- **Convenzioni:** «osservato» = misurato; «dedotto» = ricavato dal codice o dalle regole.

## 1. Ricostruzione dei casi (osservato, 100 anni)

Il rapporto militare descrive ora ogni esercito senza via dopo 30 e dopo 365 giorni di attesa:
- guerre, accessi e tregue del suo Stato;
- province che il suo Stato controlla ancora;
- chi tiene le province confinanti e perché l'esercito non vi può passare;
- se una via verso casa esiste sulla carta, ignorando le regole.

I casi lunghi sono di due tipi.

**Tipo A — una via legale esiste, ma il rientro la escludeva.**
- **Esempi:**
  - l'esercito 461 della Cambogia (KHM, 10.810 uomini) in `vnm_ha_tinh`, provincia del Đại Việt (DAI), nel 1519–1520;
  - eserciti mamelucchi (MAM) in Iraq, in province prese da terzi (`irq_al_qadisiyyah`, di QAR tenuta da JAB; `irq_dihok`, degli EMI), nel 1502 e nel 1513.
- **Come ci sono arrivati:** l'esercito era entrato in guerra in una provincia del suo nemico. Poi la provincia è passata a un **terzo Stato** con cui non c'è né guerra né tregua: per una liberazione, una pace (P1.2.1) o un'occupazione di terzi. Da quel momento l'esercito era in rientro forzato.
- **Le province confinanti erano:**
  - del terzo Stato o di altri neutrali, quindi non attraversabili;
  - del **nemico con cui era ancora in guerra**: Champa per la Cambogia, i Qara Qoyunlu per i Mamelucchi.
- **Il blocco:**
  - in quelle terre, per le regole generali di accesso, qualunque esercito in guerra può entrare;
  - il rientro forzato di P1.2.3 le escludeva ("mai terre nemiche");
  - l'IA esclude dagli ordini di guerra gli eserciti in rientro.
- **Esito:** l'esercito non poteva né rientrare né combattere. La provincia propria più vicina era a 2 province di distanza.

**Tipo B — nessuna via legale esiste.**
- **Esempio:** l'esercito 415 di Champa (circa 1.300 uomini) in `vnm_ngh_an` e `vnm_ha_tinh`, del Đại Việt, dal 1520.
- **La situazione:**
  - Champa **non controlla più nessuna provincia**: tutte le sue terre sono occupate;
  - non ha alleati con accesso;
  - ha una tregua con il Đại Việt, quindi attraversa le sue terre, ma non ha nessuna destinazione;
  - sulla carta, nessuna provincia propria raggiungibile.
- **Durata:** dura finché Champa non riprende una provincia o la tregua finisce. Senza annessioni né condizioni di pace, può durare quanto la guerra che le ha tolto le terre.

## 2. Classificazione degli eserciti (diagnostica, nessuna decisione cambiata)

Ogni esercito, ogni giorno, è in una classe. La tabella si riferisce al comportamento di P1.2.7, con il seed 7 a 100 anni (giorni-esercito / durata più lunga in giorni):

| Classe | Giorni-esercito | Più lunga | Lettura |
|---|---|---|---|
| in campagna con bersaglio: in terra nemica (occupa, assedia, tiene) | 113.924 | 120 | normale |
| in campagna: in marcia, in guerra | 62.774 | 90 | normale |
| rientro forzato in marcia | 3.325 | 109 | normale |
| **rientro forzato senza via** | **2.695** | **2.155** | casi del §1 |
| in terra neutrale senza rientro | 0 | — | non può accadere per costruzione |
| **fermo in una provincia senza Stato** | 13.543 | 1.777 | decisione dell'IA (§4) |
| ordine fermo (problema di percorso) | 71 | **1** | nessun problema di pathfinding: l'ordine si ripianifica il giorno dopo |
| fermo in casa in guerra | 237.163 | 1.584 | attesa legittima, per esempio senza bersagli a portata |
| in pace a casa | 2.690.004 | — | normale |
| in battaglia, in ritirata | 1.025 / 5.762 | 6 / 77 | normale |

Con il seed 1444 l'ordine di grandezza è lo stesso, ma i casi senza via sono pochi: 153 giorni-esercito, al massimo 32 giorni.

## 3. Correzioni applicate

### 3.1 Il rientro può passare per le terre nemiche, come ultima risorsa (tipo A)
- **Che cos'è:** un limite della regola di P1.2.3, non un errore di codice.
  - Il rientro escludeva le terre di uno Stato con cui l'esercito è in guerra.
  - Sono però le terre dove le regole di accesso già permettono a qualunque esercito di quello Stato di entrare.
- **Correzione** (`order_return`):
  1. la via si cerca prima, come prima, sulle terre proprie, alleate e di tregua;
  2. se non ce n'è, si cerca **anche** attraverso le terre dei nemici in guerra;
  3. la verifica giornaliera del percorso accetta le stesse terre, quindi un rientro avviato non viene annullato.
- **Cosa non cambia:**
  - nessuna terra neutrale viene attraversata;
  - nessun diritto di transito nuovo, nessun teletrasporto;
  - la destinazione resta una provincia propria o di uno Stato con accesso, quindi l'esercito in rientro non occupa e non assedia (non si ferma in terra nemica).
  - Se incontra un esercito nemico sulla strada, combatte, come qualunque esercito in guerra.

### 3.2 La ricerca della via non si ripete ogni giorno
- **Prima:** ogni esercito senza via rifaceva la ricerca ogni giorno.
- **Ora la ricerca avviene:**
  - il **2 di ogni mese**, il giorno dopo paci, alleanze e guerre, che si decidono il primo;
  - quando la provincia in cui sta l'esercito **cambia di mano**, oggi o ieri;
  - subito, se l'esercito aveva un ordine diventato incompatibile.
- **Determinismo:** il criterio si ricava dalla data e dalla cronologia salvata delle province, quindi è identico dopo un caricamento.
- **Effetto osservato:** in 100 anni, 91 ricerche (seed 1444) e 152 (seed 7).

### 3.3 Nessun bug tecnico nel movimento
- Gli «ordini fermi» durano al più un giorno: il percorso viene ricalcolato il giorno dopo.
- I tre «ingressi non consentiti» di P1.2.7 erano un artefatto dell'osservatore, già spiegato in quel report.
- Dopo P1.2.8, in tutte le esecuzioni: 0 ingressi non consentiti, 0 ingressi in province cambiate di mano lo stesso giorno.

## 4. Eserciti fermi con percorsi disponibili (osservato, P1.2.8, 100 anni)

Motivi per cui l'IA lascia fermo un esercito in guerra, in mesi-esercito (seed 1444 / seed 7):

| Motivo | Seed 1444 | Seed 7 | Lettura |
|---|---|---|---|
| nessun bersaglio entro 90 giorni di marcia (`war_reach_days`) | 4.130 | 4.532 | attesa strategica: non è un errore |
| mandato in marcia | 2.689 | 4.449 | — |
| tiene un'occupazione in corso | 2.101 | 3.472 | normale |
| morale sotto la soglia di marcia | 251 | 423 | normale, si riprende in pochi mesi |
| assedia | 134 | 138 | normale |
| in rientro forzato | — | 13 | — |
| in attesa di riunirsi (P1.2.5) | — | 1 | — |
| bersaglio sconsigliato (capitale troppo forte, P1.2.5) | — | — | contato a parte in `capitals_given_up` |

**Province senza Stato.**
- **Il fatto:** eserciti fermi fino a 1.777 giorni in province senza Stato, come i deserti del Kuwait per TIU e MUS, con 12.000–13.500 giorni-esercito.
- **La causa:** in guerra e senza bersagli a portata, l'IA lascia l'esercito dove si trova. In una terra senza Stato non è in rientro forzato e non ha rifornimenti.
- **Classificazione:** è una **decisione strategica dell'IA**, non un errore di regola. Va corretta con la proposta 4 di P1.2.6 (rientrare in terra propria quando non ci sono bersagli e si è in carenza), che non ho applicato.

**Nessun ordine obsoleto né problema di pathfinding:** gli ordini fermi durano al più un giorno.

## 5. Test (`tests/test_stuck_armies.cpp`, 7 test)

| Caso del brief | Test |
|---|---|
| perdita dell'accesso diplomatico (fine dell'alleanza) | `AccessLostTheArmyGoesHome` |
| conquista della provincia da parte di un terzo, con il nemico come sola uscita (il caso cambogiano) | `ATakenProvinceWithTheEnemyAsTheOnlyWayHome`: rientra attraverso il nemico, mai attraverso il neutrale, nessuna battaglia |
| fine della guerra senza accesso residuo; nuova alleanza che lo ripristina; nuovo conflitto che riapre le terre | `NoAccessLeftThenAnAllianceThenAWar` |
| nessuna destinazione legale (Stato senza province controllate) | `NoDestinationItWaitsAndLooksOnceAMonth`: non spostato, non distrutto, al più 3 ricerche in 61 giorni |
| bersaglio valido; provincia senza Stato | `AValidTargetAndALandOfNoState` |
| determinismo | `Deterministic` |
| salvataggio e caricamento durante il rientro (mondo 1444, rientro attraverso le terre di Milano) | `AReturnThroughTheEnemySurvivesASave` |

- **Verifica sul codice vecchio:** senza il ripiego attraverso le terre nemiche falliscono esattamente i due test del caso cambogiano.
- **Test esistenti:** passano tutti, compresi i 9 del rientro forzato di P1.2.3 e quelli delle capitali (P1.2.5).
- **Suite:** ci 703/703, release 703/703.

## 6. Simulazioni (osservato)

- **Invarianti:** 0 violazioni in tutte le esecuzioni.
- **Roundtrip a 50 anni:** checksum identici alla prova continua, `07eb5128eb931444` (seed 1444) e `8dc91a7ff38bdebc` (seed 7).
- **10 e 50 anni:** checksum **identici** a P1.2.7 per entrambi i seed (`69e9e9ea…`, `3a4f2316…`, `a4359bcf…`, `b870faf9…`). In quel periodo non è nato nessun caso da correggere, e la cadenza nuova non ha cambiato nulla.

| 100 anni | P1.2.7, seed 1444 | P1.2.8, seed 1444 | P1.2.7, seed 7 | P1.2.8, seed 7 |
|---|---|---|---|---|
| Giorni-esercito senza via | 153 | 72 | 2.695 | **498** |
| Attesa più lunga (giorni) | 32 | 1 | 2.155 | **396** (tipo B) |
| Rientri iniziati / conclusi | 91 / 88 | 93 / 92 | 155 / 154 | 141 / 141 |
| Logoramento durante l'attesa (uomini) | 121 | 0 | 10.616 | 229 |
| Eserciti distrutti o sciolti durante l'attesa | 0 | 0 | 0 | 0 |
| Ingressi non consentiti | 0 | 0 | 3 (artefatto, §3.3) | 0 |
| Ricerche della via | quotidiane | 91 | quotidiane | 152 |
| Fermi in province senza Stato (giorni, più lunga) | 5.247 (1.199) | 6.381 (1.205) | 13.543 (1.777) | 12.358 (1.777) |
| Logoramento totale | 760.470 | 746.642 | 1.132.086 | 1.105.773 |
| Battaglie / province occupate / guerre | 451 / 1.201 / 114 | 425 / 1.111 / 112 | 775 / 1.835 / 146 | 713 / 1.820 / 145 |
| Quota militare delle spese | 26,0 % | 25,1 % | 25,0 % | 25,7 % |
| Tesorerie negative, bancarotte | 0 | 0 | 0 | 0 |

A 100 anni le storie divergono dopo il primo caso corretto, quindi le differenze sui totali (logoramento, battaglie) non sono attribuibili alla sola modifica.

## 7. Classificazione dei problemi

| Tipo | Problema | Stato |
|---|---|---|
| **Bug tecnici** | nel movimento e nel rientro: nessuno trovato | — |
| | nell'osservatore: ingressi giudicati a fine giornata (P1.2.7) | corretto in P1.2.7 |
| **Limiti delle regole diplomatiche** | il rientro forzato escludeva le terre dei nemici in guerra (tipo A) | **corretto** (§3.1), dentro le regole di accesso esistenti |
| | ricerca quotidiana senza cambiamenti | **corretto** (§3.2) |
| | senza tregua (pace senza diplomazia) e senza nemici confinanti, l'esercito resta tra terre neutrali | documentato: serve un diritto di transito, non creato |
| **Decisioni strategiche dell'IA** | eserciti fermi senza bersagli a portata | attesa legittima |
| | eserciti fermi in province senza Stato, in carenza | proposta 4 di P1.2.6, non applicata |
| **Situazioni non risolvibili senza nuove meccaniche** | tipo B: uno Stato senza province controllate e senza alleati non ha nessuna destinazione | alternative al §8 |

## 8. Alternative per il tipo B (non applicate)

1. **Scioglimento dopo un'attesa lunga.** L'IA scioglie un esercito in rientro senza via da più di `n` mesi, risparmiando il mantenimento.
   - Pro: non crea diritti né teletrasporti.
   - Contro: per il giocatore va chiesto, non imposto.
2. **Diritto di uscita minimo** verso la provincia accessibile più vicina, attraverso una sola provincia neutrale.
   - È un diritto di transito nuovo: il brief lo esclude, quindi serve una decisione di progetto.
3. **Esilio presso un alleato o un protettore.** Richiede alleanze o vassallaggi da cercare apposta: meccanica diplomatica nuova.
4. **Pace con condizioni o annessioni.** È la soluzione strutturale: uno Stato senza province controllate oggi non esiste in nessun trattato.
