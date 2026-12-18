# ED-3.7 — Memoria storica e cronologia mondiale — rapporto

Data: 7 dicembre 2026. Stato proposto: **completata con riserve**, in attesa di revisione. ED-3.8 non iniziata.
Audit preliminare: [ED_3_7_CHRONICLE_AUDIT.md](ED_3_7_CHRONICLE_AUDIT.md).

## 1. Che cosa è stato costruito

Una cronologia unica, persistente e solo in aggiunta (`sim/chronicle.{hpp,cpp}`, `GameState::chronicle`) che
raccoglie i fatti già registrati dai registri di dominio. I registri restano la verità del loro dominio: la
cronologia ne è un indice storico, non una fonte concorrente.

| Fonte (registro) | Evento nella cronologia | Aggancio |
|---|---|---|
| eventi politici (`political_events`) | successioni, estinzioni, rinomine, fondazioni, dissoluzioni, rivolte… | `record_political_event` |
| cronologia territoriale ED-3.5 | cessioni, annessioni, occupazioni, liberazioni, capitali | `note_territorial_change`, `note_capital_move`, `~TerritoryScope` |
| trattati ED-3.6 (in vigore e archivio) | firma e fine con stato | `sign_treaty`, `end_treaty` |
| violazioni, riconoscimenti ED-3.6 | violazione, riconoscimento/rifiuto/revoca/richiesta | `record_violation`, `note_recognition` |
| versioni araldiche ED-3.4 | nuovo stemma | `adopt` |
| battaglie (sopra la soglia) | battaglia con vincitore e uomini | `end_battle` |
| crisi economiche | inizio e fine | apertura e recupero in `crises.cpp` |
| relazioni di guerra della campagna | dichiarazione, ingresso, fine | sistema giornaliero `chronicle` (`observe_wars`) |

Ogni evento ha: id permanente, giorno, categoria (12), tipo, importanza (1–5), soggetto e altri Stati, province,
guerra (id della dichiarazione), trattato, dinastia, episodio, eventi collegati, **fonte e id nella fonte**
(chiave di idempotenza), **provenienza** (scenario, simulazione, giocatore, migrazione, sviluppo, derivata),
**attendibilità** (documentato, ricostruzione, non verificato, simulato, migrato, incompleto), causa, dettaglio,
riferimento e **istantanea dei nomi** degli Stati in quel giorno (i titoli non cambiano se uno Stato cambia nome).

Regole del modello:
- **Nessuna storia inventata**: nessun testo generato, nessun LLM; i titoli sono modelli italiani compilati dai
  valori registrati. Nessun fatto anteriore al 1444.
- **Avvio**: un evento «Situazione iniziale della campagna — 1444» (provenienza scenario, attendibilità «non
  verificato»), uno «all'inizio della campagna» per ogni Stato con territorio (minore), le alleanze e le guerre
  dello scenario. Nessuna «fondazione» per gli Stati del 1444.
- **Nessuna perdita silenziosa**: nessun limite al numero di eventi. Le lacune note (eventi usciti dai registri
  limitati prima di ED-3.7, guerre senza registro nei salvataggi migrati) sono dichiarate come `ChronicleGap`.
- **Nessun evento fantasma**: i fatti territoriali entrano solo quando l'operazione (`TerritoryScope`) si chiude
  con successo; un'operazione annullata non lascia storia.
- **Episodi**: una fondazione con territorio, riconoscimento e stemma; una guerra dalla dichiarazione alla pace,
  con battaglie, cessioni e fine; una rivolta con i suoi eventi.
- **Determinismo**: nessun numero casuale, fuori dal checksum, nessuna regola della simulazione la legge.
- Regole in `data/rules/chronicle.json` (soglie di battaglia, grande potenza, cessione importante, guerra
  mondiale, occupazioni, sostituzioni d'importanza).

Indici derivati (mai salvati): per chiave di fonte, Stato, provincia, dinastia, guerra, trattato, episodio,
collegamenti inversi, testo. `query_chronicle` sceglie l'indice più piccolo, cerca per data con ricerca binaria,
filtra e pagina. `past_map(day)` ricostruisce titolari e controllori di un giorno passato annullando gli eventi
territoriali successivi.

## 2. Memoria e migrazione

- Formato di salvataggio **34** (blocco `chronicle` con chiavi compatte); migrazione 33 → 34 idempotente.
- Un salvataggio senza cronologia è ricostruito dai registri esistenti in ordine (giorno, rango, id), con
  provenienza «migrazione», senza inventare: le guerre in corso diventano «in guerra (in corso alla migrazione)»;
  guerre e battaglie concluse prima della migrazione non hanno registro e sono dichiarate come lacuna, come la
  storia diplomatica testuale anteriore a ED-3.6. Ricostruire di nuovo non aggiunge nulla.
- Dopo un caricamento gli indici si ricostruiscono; un secondo ciclo salva/carica non aggiunge eventi.

## 3. Interfaccia

- **Cronologia del mondo** (tasto **L**, voce «Cronologia» nella colonna di navigazione, `chronicle_ui.cpp`):
  superficie ampia nella colonna sinistra; categorie, importanza minima, provenienza, ricerca nei titoli e nei
  nomi, ordine (dal più recente / dal più antico), periodo (tutta la storia, 10, 25, 50, 100 anni) con periodo
  precedente/successivo, Inizio, Oggi; filtri di ambito (Stato, provincia, guerra, trattato, episodio) rimovibili;
  pagine da 40; dettaglio con causa, dettaglio, Stati coinvolti (cronologia dello Stato, pannello dello Stato),
  province (cronologia e vista), storia della guerra, del trattato, dell'episodio, eventi collegati, provenienza,
  attendibilità, fonte del dato, evento precedente/successivo.
- **Mappa storica**: «Mappa a questa data» e, per gli eventi territoriali, «Mappa il giorno prima»: la mappa
  politica disegna una copia della campagna con i titolari ricostruiti; una fascia dice data e completezza
  («ricostruzione completa» o il motivo per cui è parziale) con «Torna al presente» (anche Esc).
- **Cronologia dello Stato**: sezione nella scheda «Stato» del pannello nazionale (ultimi 10 eventi) e azione
  «Apri la cronologia dello Stato».
- **Storia della provincia**: sezione nel pannello della provincia (ultimi 8 eventi) e pulsante cronologia.
- Comando di script `chronicle` nell'editor (apertura, filtri, scelta, ambito, mappa) per screenshot e smoke test.

## 4. Test

Nuovo file `tests/test_chronicle.cpp`, 12 test attivi `Chronicle37.*`, tutti passati, più 1 disabilitato
(problema preesistente, § 8):

| Area del brief | Test |
|---|---|
| avvio dalla situazione dello scenario, nessuna fondazione | `ANewGameStartsFromTheSituationOfTheScenarioNotFromFoundings` |
| un fatto una volta, nomi del giorno | `PoliticalFactsEnterOnceWithTheNamesOfTheirDay` |
| episodio di fondazione (territorio, riconoscimento, stemma) | `AFoundingIsOneEpisodeWithItsTerritoryRecognitionAndArms` |
| episodio di guerra fino alla pace | `AWarIsAnEpisodeFromDeclarationToPeace` |
| operazione annullata senza storia | `AnOperationUndoneLeavesNoHistory` |
| trattati, violazioni, riconoscimenti | `TreatiesViolationsAndRecognitionsAreRemembered` |
| Stato dissolto e mappa del passato | `ADissolvedStateKeepsItsHistoryAndThePastMapShowsIt` |
| filtri, ricerca, paginazione coerenti | `QueriesFilterSearchAndPageConsistently` |
| nessun effetto sulla simulazione | `RecordingTheHistoryChangesNothingInTheSimulation` |
| determinismo e indici ricostruiti uguali | `TheSameSeedGivesTheSameHistoryAndTheIndicesRebuildAlike` |
| formato 34, migrazione dal 33, idempotenza | `Format34KeepsTheHistoryAndFormat33IsRebuiltWithoutInventing` |
| titolo per ogni tipo (regressione dal test di carico) | `EveryKindOfEveryCategoryHasATitle` |

Suite complete, eseguite in sequenza: **CI** (clang, `-Werror`) 1663 passati, 8 saltati, 1 disabilitato, 0
falliti; **Release** 1663 passati, 8 saltati, 1 disabilitato, 0 falliti. Il test di regressione
`EveryKindOfEveryCategoryHasATitle` è stato aggiunto dopo queste due esecuzioni ed è stato eseguito col filtro
`Chronicle37.*` (12/12 passati); il conteggio della suite completa con esso sarebbe 1664.
Il test di carico ha trovato un difetto reale: il titolo di un evento economico che non è una crisi leggeva una
sottostringa oltre la fine (eccezione). Corretto e coperto dal nuovo test.

## 5. Campagne

`tests/bench_chronicle.cpp` (attivo solo con `AETERNUM_ED37_BENCH`), binario Release, giocatore Venezia, nessuno
scenario forzato. Invarianti controllate ogni 10 anni.

| Seme | Anni | Eventi | Invarianti violate | Registri coperti | Salva/carica identico |
|---|---|---|---|---|---|
| 1444 | 30 | 2646 | 0 | 100 % (2114/2114 record) | sì |
| 7 | 30 | 2712 | 0 | 100 % (2121/2121) | sì |
| 2026 | 30 | 2866 | 0 | 100 % (2229/2229) | sì |
| 1444 | 100 | 5474 | 0 | 100 % (4625/4625) | sì |

Completezza: per ogni record dei registri politico, territoriale, trattati (firma e fine), violazioni,
riconoscimenti, araldica e crisi, la chiave di fonte è presente nella cronologia; nessun record mancante. Ogni
guerra aperta nelle relazioni ha la sua dichiarazione aperta nella cronologia (1/1, 5/5, 7/7, 2/2).

Composizione (seme 1444, 100 anni): diplomazia 1243, dinastia 1113, economia 1079, territorio 1074, militare
397, Stati 260, guerra 190, società 93, politica 18, araldica 7. Importanza: minore 3191, normale 1958,
importante 324, maggiore 1 (l'evento d'avvio), epocale 0. Provenienza: scenario 277, simulazione 5197.

## 6. Prestazioni

**Prima/dopo (stesso seme, stesso numero di giorni)**: simulatore ED-3.6 contro ED-3.7, 1826 giorni, 5 esecuzioni
alternate per binario e seme, ms per giorno:

| Seme | ED-3.6 mediana [min–max] CV | ED-3.7 mediana [min–max] CV | Checksum |
|---|---|---|---|
| 1444 | 8,709 [7,878–8,934] 4,5 % | 8,367 [7,944–8,477] 2,3 % | identico (f8669e21a3a64720) |
| 7 | 8,491 [8,037–9,024] 4,1 % | 8,750 [8,622–8,993] 1,4 % | identico (f13a7f3bb50dace7) |
| 2026 | 8,869 [7,885–9,210] 5,9 % | 8,461 [8,237–10,127] 7,9 % | identico (897a916b9dc9e835) |

Le differenze (−3,9 %, +3,0 %, −4,6 %) stanno dentro la variabilità: nessun costo misurabile sul tempo per
giorno. La macchina era più lenta che nella misura del 4 dicembre (circa 5 ms/giorno allora, per entrambi i
binari); il confronto è valido perché alternato. Il rallentamento di ED-3.6 non è attribuito a questa fase.

**Costo proprio della cronologia**, misurato a parte (5 ripetizioni, mediana [min–max] CV):

| Misura | 30 anni (1444) | 100 anni (1444) |
|---|---|---|
| ricostruzione completa dai registri (tutte le pubblicazioni) | 15,1 ms [14,6–15,8] 2,5 % | 35,2 ms [35,1–37,8] 2,8 % |
| ricostruzione indici | 9,8 ms [9,7–10,7] 4,0 % | 23,7 ms [23,2–24,2] 1,5 % |
| osservatore delle guerre, 1000 giorni | 3,4 ms [3,2–3,6] 3,2 % | 4,6 ms [4,3–4,7] 3,6 % |
| memoria stimata della cronologia | 4,1 MB | 8,6 MB |

Su 30 anni la cronologia costa nell'ordine di 50 ms in tutto (pubblicazioni + osservatore), contro oltre due
minuti di simulazione.

**Carico**: 50 000 eventi sintetici (provenienza «sviluppo») su un secolo, sopra la campagna reale (50 277 in
tutto), 5 ripetizioni:

| Misura | Mediana [min–max] CV |
|---|---|
| pubblicazione di 50 000 eventi | 390 ms [380–515] 12,3 % (7,8 µs/evento) |
| invarianti della cronologia | 39,9 ms [38,7–40,3] 1,6 %, 0 problemi |
| ricostruzione indici | 544 ms [529–576] 3,2 % |
| pagina del mondo / pagina profonda | 0,50 ms / 0,48 ms |
| Stato / provincia / decennio | 0,006 / 0,003 / 0,044 ms |
| categoria + importanza | 0,79 ms |
| ricerca testuale (267 risultati / nessuno) | 8,3 ms / 4,3 ms |
| mappa del passato a metà secolo | 0,09 ms |
| salvataggio / caricamento (40,5 MB) | 2,4 s / 2,9 s, cronologia identica |
| memoria stimata | 65 MB |

## 7. Verifica visiva

Gioco reale (binario Release), cartella di salvataggio temporanea, script
`artifacts/phase-ed-3.7/sessione_cronologia.txt` (log `.log`), catture in `artifacts/phase-ed-3.7/screenshots/`.
**FORZATO** = situazione provocata da script (guerra Aragona–Portogallo e pace con cessione di Faro). Tutte le
catture sono state aperte e controllate.

| # | File | Contenuto | Origine |
|---|---|---|---|
| 01 | `01_cronologia_del_mondo_1444.png` | cronologia al 1444, dal più antico: avvio e Stati iniziali | naturale |
| 02 | `02_evento_iniziale_situazione_della_campagna.png` | dettaglio dell'evento d'avvio con provenienza e fonte | naturale |
| 03 | `03_cronologia_dopo_dieci_anni.png` | 1137 eventi dopo dieci anni | naturale |
| 04 | `04_filtro_categoria_guerra.png` | categoria Guerra: 53 eventi | naturale |
| 05 | `05_filtro_importanza.png` | «Da importante»: 33 eventi | naturale |
| 06 | `06_ricerca_testuale.png` | ricerca «castiglia»: 12 eventi | naturale |
| 07 | `07_navigazione_per_periodo.png` | periodo di 10 anni dal 1444, dal più antico | naturale |
| 08 | `08_paginazione.png` | pagina 2 di 29 | naturale |
| 09 | `09_cronologia_di_uno_stato.png` | ambito Corona di Castiglia | naturale |
| 10 | `10_scheda_stato_cronologia.png` | scheda «Stato»: sezione «Cronologia dello Stato» | naturale |
| 11 | `11_dettaglio_dichiarazione_di_guerra_FORZATO.png` | dichiarazione con Stati, storia della guerra | FORZATO |
| 12 | `12_storia_della_guerra_FORZATO.png` | ambito guerra | FORZATO |
| 13 | `13_trattato_di_pace_eventi_collegati_FORZATO.png` | pace con clausole, provincia, eventi collegati | FORZATO |
| 14 | `14_storia_del_trattato_FORZATO.png` | ambito trattato | FORZATO |
| 15 | `15_pannello_provincia_storia_FORZATO.png` | Faro: «Storia della provincia» | FORZATO |
| 16 | `16_cronologia_di_una_provincia_FORZATO.png` | ambito provincia Faro: pace, cessione, occupazione | FORZATO |
| 17 | `17_mappa_storica_alla_data_FORZATO.png` | mappa al 19 gennaio 1454: Faro di nuovo portoghese | FORZATO |
| 18 | `18_finestra_piccola_nessun_risultato.png` | finestra 1280×720, ricerca senza risultati | naturale |

Difetti trovati guardando le catture e corretti prima delle catture finali: caratteri ‹ › assenti dal font
(apparivano «?», sostituiti da icone), pulsanti e scelte troncati, segno d'importanza sovrapposto al titolo,
dettaglio di un evento fuori dai filtri dopo un cambio di filtro, pulsante della provincia troncato, fascia della
mappa storica tagliata. Nella cattura 10 l'intestazione della sezione è appena sopra il bordo visibile (si
vedono le righe).

**Smoke test, scriptato e non manuale** (`artifacts/phase-ed-3.7/smoke_cronologia.txt`, log `.log`): Venezia,
patto con Milano e garanzia a Ferrara dai pulsanti della scheda, 365 giorni, cronologia di Venezia (3 eventi),
salvataggio, caricamento (425 eventi prima e dopo), 30 giorni, mappa al 1444-01-01 (completa), ritorno al
presente, chiusura. Cattura finale `smoke_cronologia_venezia.png` (mappa del presente dopo la chiusura).

**Verifica manuale**: non eseguita. Nessuna sessione è stata giocata a mano; tutte le interazioni sono passate
dallo script dell'editor. Resta da fare una breve prova reale con mouse e tastiera.

## 8. Riserve

**Bloccanti**: nessuna nota.

**Importanti**
- Verifica manuale reale non eseguita (§ 7).
- Calibrazione dell'importanza: in 100 anni nessun evento «epocale» e un solo «maggiore» (l'avvio). Le regole
  sono configurabili (`data/rules/chronicle.json`) ma non sono state tarate su campagne lunghe; le soglie
  dell'IA non sono state toccate per creare storia.
- Problema preesistente trovato e non corretto: una partita continuata dopo un caricamento diverge dalla stessa
  partita mai salvata, **anche con la cronologia spenta** (test `DISABLED_KnownIssue…`). Non è causato da ED-3.7.

**Minori**
- Una guerra aperta e chiusa nello stesso giorno non è vista dall'osservatore giornaliero; nello stesso giorno le
  guerre seguono gli altri eventi.
- La ricerca testuale abbassa solo l'ASCII («Ō» non trova «ō»); è lineare (8 ms su 50 000 eventi).
- Le istantanee dei nomi dei salvataggi migrati vengono dalla storia delle identità, non dal giorno esatto.
- La mappa storica cambia i colori dei titolari; etichette, eserciti e pannelli restano quelli di oggi (detto
  nella fascia solo come data e completezza).
- I file di localizzazione non sono caricati dal codice: titoli e nomi sono in italiano nel sorgente.
- Memoria: circa 1,3 KB per evento sintetico (istantanee dei nomi e testi); 8,6 MB per 100 anni reali.
- Indici ricostruiti al caricamento: 0,5 s con 50 000 eventi.

**Miglioramenti futuri**: ricerca con normalizzazione Unicode e indice per parole; esportazione della cronologia;
etichette storiche sulla mappa del passato; taratura dell'importanza per grandi potenze e guerre generali.

## 9. Prerequisiti per ED-3.8

- Revisione e accettazione di ED-3.7 (formato di salvataggio 34).
- Prova manuale breve della cronologia.
- Decisione sulla taratura dell'importanza.
- Decisione sul problema preesistente della divergenza dopo il caricamento, prima di basare altro sulla
  ripresa delle partite.

## 10. Vincoli rispettati

Nessun commit, push, cambio di branch, `git reset --hard` o `git clean`; salvataggi dell'utente non toccati (sempre
`--saves` in una cartella temporanea); nessuna nuova dipendenza né framework grafico; nessun processo lasciato
aperto; CI e Release eseguite in sequenza; numerazione delle fasi economiche invariata.
