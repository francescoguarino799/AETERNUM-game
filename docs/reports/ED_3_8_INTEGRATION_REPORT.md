# ED-3.8 — Integrazione sistemica e simulazione autonoma del mondo

Rapporto della fase ED-3.8, ultima della Macrofase 3. Data: 7 dicembre 2026. Brief: «AETERNUM — ED-3.8 — Integrazione
sistemica e simulazione autonoma del mondo». Nessun commit, nessun cambio di branch; le modifiche locali preesistenti
(138 voci) sono intatte.

## A. Verdetto

**Proposta come completata con riserve, in attesa di revisione.**

Fatto:

- Memoria strategica dei 300 Stati ricavata dalla cronaca (ED-3.7), con decadimento senza cancellazione,
  provenienza e attendibilità (sezione C).
- Un obiettivo strategico per Stato (sette obiettivi), con priorità, durata, ciclo di revisione, tempo minimo di
  tenuta, soglia d'emergenza e margine contro l'oscillazione; salvato (formato 36) e nel checksum (sezione D).
- Gli obiettivi agiscono solo attraverso le decisioni che già esistono: diplomazia, guerra, pace, ribelli,
  alleanze (sezione E). Nessun secondo motore, nessun sistema duplicato.
- 10 campagne organiche (3 da 100 anni, 7 da 50 anni pieni) sui semi richiesti 1444, 7, 2026 e su altri sette;
  ognuna salvata e ricaricata alla fine con lo stesso checksum (sezione F).
- I 10 controlli di determinismo e continuità, compreso un salvataggio durante una guerra civile nata da sola
  (sezione G).
- Benchmark contro ED-3.7B, 5 esecuzioni per misura (sezione H).
- I due controlli tecnici chiesti: avviso non bloccante per i salvataggi di formato 34; salvataggio e caricamento
  durante una rivolta.
- Un difetto preesistente (ED-3.6) trovato dalle campagne e corretto: un salvataggio fatto tra la scadenza di un
  trattato e il primo del mese successivo non si ricaricava (sezione J).

Riserve:

1. **La prova manuale dei 23 controlli della cronologia (ED-3.7) non è stata fatta dal proprietario.** Resta da fare;
   non è dichiarata eseguita.
2. Le prove di continuità durante un'indipendenza sono forzate (il movimento è avviato dal test): in 10 campagne
   nessuna indipendenza è avvenuta da sola (sezione F). La continuità durante una rivolta è provata anche su una
   guerra civile organica (seme 777).
3. Nessun sistema di conoscenza: uno Stato ricorda solo i fatti a cui ha preso parte (sezione C).
4. In 10 campagne nessuno Stato nasce o scompare e nessuna alleanza viene rotta, nemmeno dalla nuova regola
   dell'obiettivo; entrambi i fenomeni c'erano già in ED-3.7B (sezione F, J).
5. Nessuna nuova interfaccia: piani e memoria non sono visibili nel gioco, solo nei riepiloghi del simulatore e nei
   test. `src/ui/` non è stato toccato.

## B. Architettura

Un solo modulo nuovo, `sim/strategy` (`strategy.hpp` 160 righe, `strategy.cpp` 549), e un sistema mensile nuovo,
`strategy`, nell'ordine canonico tra `states` e `diplomacy`:

```
territorio, economia, mercati, finanza, politica commerciale, crisi, IA economica
→ morale, rifornimenti, chiusura delle campagne, IA militare
→ successione, politica, ribellione, Stati
→ strategy (ED-3.8)
→ diplomazia, trattati, IA diplomatica, IA dei trattati, guerra e pace, città, corona, eventi di corte
```

Il sistema legge ciò che i sistemi precedenti hanno appena prodotto (crisi, ribellioni, nascite di Stati, fatti della
cronaca) e lascia un piano che la diplomazia e la guerra dello stesso mese usano. Non estrae numeri casuali.

Flusso:

```
cronaca (ED-3.7, salvata) ──lettura incrementale──► memoria strategica (derivata, non salvata)
                                                          │
Stati, eserciti, crisi, rivendicazioni ──────────────────►│ weigh_goals
                                                          ▼
                                                 piani (salvati, formato 36)
                                                          │
            ┌──────────────┬───────────────┬──────────────┼───────────────┐
            ▼              ▼               ▼              ▼               ▼
      opinione        alleanze        guerra d'iniziativa  pace          ribelli
   (diplomacy)      (diplomacy,       (diplomacy)        (war_peace)    (rebellion)
                     treaties)
```

Punti di contatto con il codice esistente, tutti piccoli e motivati:

| File | Modifica |
|---|---|
| `sim/diplomacy.cpp` | parte «memoria storica» dell'opinione; sollievo e alleato contro una minaccia comune nelle alleanze; porta della guerra d'iniziativa e della pretesa dinastica; bersaglio della riconquista preferito; nemico ricordato più debole agli occhi |
| `sim/treaties.cpp` | rottura di un'alleanza con l'alleato diventato la minaccia; correzione della validazione dei trattati a scadenza |
| `sim/war_peace.cpp` | tolleranza della pace secondo l'obiettivo |
| `sim/rebellion.cpp` | soglia di trattativa con i ribelli per chi lotta per sopravvivere |
| `sim/save.*` | formato 36 (piani), migrazione 35→36, avviso per i salvataggi di formato < 35 con eserciti in marcia |
| `sim/simulation.*` | campi `strategies`, `strategic_memory`, `strategy_rules`; piani nel checksum |
| `sim/engine.*` | regole `data/rules/strategy.json`, installazione del sistema, nome canonico |
| `sim/main.cpp` | due righe nel riepilogo di `aeternum_sim run`: piani e cronaca |

Regole in `data/rules/strategy.json` (valori di progetto, non dati storici); `docs/ai.md` ha una sezione nuova.

## C. Memoria

**Fonte.** Solo la cronaca di ED-3.7, letta nell'ordine dei suoi id. La memoria non è salvata: al caricamento si
ricostruisce dalla cronaca (che è salvata) e coincide con quella della partita mai salvata
(`Continuity38.PlansAndRelationsComeBackWholeAfterLoading`, `Strategy38.TheMemoryIsAPureFunctionOfTheChronicle`).

**Fatti ricordati.**

| Tra due Stati (A ricorda B) | Della storia propria |
|---|---|
| W guerra combattuta contro B | C guerra civile iniziata, E finita |
| A guerra combattuta dalla stessa parte | X cambio di regime |
| L province perse a favore di B, G guadagnate | D dinastia estinta |
| V trattato violato da B ai danni di A | Q insurrezione |
| R riconoscimento rifiutato o revocato da B | P province cedute per trattato, N fondazione o liberazione, S successione contestata |

Ogni fatto conserva giorno, importanza dell'evento, id della cronaca (provenienza) e attendibilità in millesimi
(documentato, simulato, ricostruzione, migrato, incompleto, non verificato).

**Persistente e contestuale.** La parte persistente sono i fatti: mai cancellati, ordinati, con l'id dell'evento da
cui vengono. La parte contestuale è il riassunto pesato al momento della domanda (`MemorySummary`): rancore,
gratitudine, rivalità, province perse di recente.

**Decadimento senza cancellazione.** Peso = valore × H / (H + età), H = 25 anni: metà a 25 anni, un terzo a 50, mai
zero. Gli eventi maggiori ed epocali non scendono sotto il 10% del loro valore. Il peso è moltiplicato per
l'attendibilità. La parte d'opinione «memoria storica» resta fra −60 e +30 punti. Le violazioni non sono pesate qui:
la fiducia di ED-3.6 le pesa già (nessun doppio conto).

**Limite dichiarato.** Non esiste un sistema di conoscenza o di informazione: uno Stato ricorda i fatti a cui ha
preso parte (come soggetto o come altra parte) e sa ciò che ogni Stato vede sulla mappa (confini, guerre in corso),
mai gli affari privati degli altri. Una guerra lontana tra due terzi non entra nella sua memoria.

**Costo.** Sezione H.

## D. Intelligenza strategica

Sette obiettivi, pesati ogni volta da `weigh_goals` sui dati esistenti:

| Obiettivo | Quando | Punteggio |
|---|---|---|
| consolidare | stabilità negativa, crisi, guerra civile, movimento armato, regime o dinastia nuovi o fondazione negli ultimi 5 anni | il fattore maggiore + ¼ degli altri (guerra civile 900) |
| sopravvivere | un vicino ostile con forze (alleati compresi) ≥ 1,5 volte le nostre; una guerra persa (punteggio ≤ −40) | 400 + eccesso / 5; 800 |
| ricostruire | province cedute negli ultimi 10 anni; bancarotta o debito | 600 − 40 × anni; 400 |
| recuperare | rivendicazioni o province perse negli ultimi 50 anni su un vicino non più forte di 1/0,8 volte noi, stabilità ≥ 0 | 300 + 60 × rivendicazioni + 20 × province, max 800 |
| contenere | un vicino rivale fra 1 e 2,5 volte le nostre forze | 450 |
| espandere | stabile, in pace, tesoro sufficiente, un vicino più debole | 350 |
| conservare | sempre | 250 |

**Ciclo di decisione.** Revisione una volta l'anno, in un mese proprio di ogni Stato (dal tag: i 300 Stati non
rivedono tutti a gennaio), oppure prima se un fatto nuovo lo riguarda. Un obiettivo resta almeno 24 mesi, salvo
emergenza (sopravvivere o consolidare ≥ 700); un obiettivo nuovo sostituisce il vecchio solo se lo supera, pesato
oggi, di 120 punti. Ogni piano registra obiettivo, bersaglio, data di scelta, ultima revisione, punteggio, motivo
(codice stabile), fattori e numero di cambi.

**Diagnostica separata dalla cronaca.** Le scelte vanno nei contatori diagnostici dell'IA (`strategy:first:*`,
`strategy:kept`, `strategy:held`, `strategy:not_better`, `strategy:changed:a>b`, `war_gate:goal_*`,
`treaty_ai:alliance_broken_by_goal`) e nella telemetria di `aeternum_sim lab --telemetry`. Nessun evento della cronaca
pubblica nasce da un cambio di piano.

**Oscillazione misurata.** Nelle 10 campagne: 0,008–0,013 cambi per Stato e per anno. Il caso più mobile è il
Sultanato mamelucco, 24–27 cambi in 100 anni (uno ogni 4 anni circa), sempre dopo i 24 mesi minimi.

## E. Autonomia

Ogni effetto passa per una funzione che esisteva già e per gli stessi controlli del giocatore.

| Ambito | Effetto | Dove |
|---|---|---|
| Diplomazia | opinione con la memoria storica; chi deve sopravvivere o contenere accetta alleati meno graditi (20 punti) e preferisce chi teme la stessa minaccia (+30) | `diplomacy.cpp` |
| Politica e territorio | chi consolida, sopravvive o ricostruisce non inizia guerre d'iniziativa né pretese dinastiche; chi recupera preferisce il vicino che tiene le sue province (+150‰ di probabilità) | `diplomacy.cpp` |
| Militare | un nemico ricordato sembra fino al 30% più debole come bersaglio; chi sopravvive tratta con ribelli forti al 60% invece che all'80% | `diplomacy.cpp`, `rebellion.cpp` |
| Economia e pace | chi consolida, sopravvive o ricostruisce accetta una pace più dura (10–15 punti) | `war_peace.cpp` |
| Alleanze | un alleato diventato la minaccia dell'obiettivo viene lasciato | `treaties.cpp` |

L'economia non ha un effetto proprio: l'IA economica di ED-3.x resta com'è; l'obiettivo «ricostruire» nasce dal
debito e dalla bancarotta e chiude le guerre d'iniziativa, cioè le spese più grandi.

Ogni effetto ha un test forzato che lo verifica (`Strategy38.Forced*`, 11 test). I test forzati provano una regola,
mai l'autonomia: l'autonomia si misura solo nelle campagne organiche.

## F. Campagne

Binario Release di ED-3.8, `aeternum_sim run --root . --seed N --days D --roundtrip-at D FILE`: il mondo gioca da
solo dal 1° gennaio 1444, senza giocatore che decide, senza eventi creati a mano. Gli unici eventi programmati sono
quelli documentati del dataset (fine dei regni noti), uguali in ED-3.7B. Tutto ciò che segue è **organico**; nessun
numero viene da test forzati. Analisi: `artifacts/phase-ed-3.8/analizza_campagne.js` sul salvataggio finale,
risultati in `artifacts/phase-ed-3.8/campagne.json`, riepiloghi in `artifacts/phase-ed-3.8/campagne/`.

Ogni campagna parte da 300 Stati, di cui 259 con territorio. In ognuna, alla fine, il salvataggio e il ricaricamento
danno lo stesso checksum.

| Seme | Periodo | Anni | Stati con terra inizio → fine | Eventi organici | Guerre dichiarate | Paci | Durata mediana guerre | Alleanze firmate / rotte | Violazioni | Cessioni | Regimi cambiati | Insurrezioni / guerre civili | Indipendenze | Stati nati / finiti |
|---|---|---:|---|---:|---:|---:|---:|---|---:|---:|---:|---|---:|---|
| 1444 | 1444-01-01 → 1544-01-01 | 100 | 259 → 259 | 4885 | 56 | 82 | 0,5 a | 42 / 0 | 1 | 37 | 6 | 0 / 0 | 0 | 0 / 0 |
| 7 | 1444-01-01 → 1544-01-01 | 100 | 259 → 259 | 4987 | 56 | 90 | 1,0 a | 40 / 0 | 0 | 65 | 3 | 0 / 0 | 0 | 0 / 0 |
| 2026 | 1444-01-01 → 1544-01-01 | 100 | 259 → 259 | 5583 | 53 | 96 | 0,67 a | 43 / 0 | 0 | 53 | 6 | 0 / 0 | 0 | 0 / 0 |
| 1 | 1444-01-01 → 1494-01-01 | 50 | 259 → 259 | 2844 | 28 | 45 | 0,92 a | 35 / 0 | 0 | 44 | 4 | 0 / 0 | 0 | 0 / 0 |
| 42 | 1444-01-01 → 1494-01-01 | 50 | 259 → 259 | 3219 | 39 | 62 | 1,0 a | 40 / 0 | 1 | 53 | 4 | 0 / 0 | 0 | 0 / 0 |
| 99 | 1444-01-01 → 1494-01-01 | 50 | 259 → 259 | 3628 | 41 | 75 | 1,5 a | 39 / 0 | 0 | 55 | 4 | 0 / 0 | 0 | 0 / 0 |
| 314 | 1444-01-01 → 1494-01-01 | 50 | 259 → 259 | 3139 | 31 | 58 | 1,16 a | 35 / 0 | 0 | 41 | 4 | 0 / 0 | 0 | 0 / 0 |
| 777 | 1444-01-01 → 1494-01-01 | 50 | 259 → 259 | 3012 | 32 | 50 | 1,17 a | 37 / 0 | 2 | 34 | 5 | 5 / 5 | 0 | 0 / 0 |
| 1066 | 1444-01-01 → 1494-01-01 | 50 | 259 → 259 | 2769 | 27 | 43 | 0,92 a | 35 / 0 | 2 | 44 | 2 | 2 / 2 | 0 | 0 / 0 |
| 4096 | 1444-01-01 → 1494-01-01 | 50 | 259 → 259 | 3187 | 37 | 55 | 1,16 a | 39 / 0 | 1 | 35 | 4 | 0 / 0 | 0 | 0 / 0 |

«Paci» conta le coppie di belligeranti che hanno firmato (una guerra con alleati ne chiude più d'una). Guerre aperte
alla fine: una nei semi 1444, 314 e 4096, dichiarate da 0,1–0,8 anni; una nel seme 99 (Lituania contro Moldavia),
aperta da 2,8 anni. Una sola guerra di 10 anni o più in
tutte le campagne (Impero ottomano contro Principato di Valacchia, 11,8 anni, seme 1444).

**Obiettivi alla fine** (simili in tutti i semi): conservare 203–216, sopravvivere 26–36, recuperare 8–13,
contenere 2–4, espandere 1–3, consolidare 0–6. Il motivo di «sopravvivere» è sempre un vicino ostile più forte;
quello di «recuperare» sempre rivendicazioni e province perse.

**Confronto con ED-3.7B** (seme 1444, primi 50 anni, stesso conteggio dalla cronaca): guerre 40 contro 40, alleanze
37 contro 38, cessioni 36 contro 44. La strategia sposta le scelte (meno guerre d'iniziativa per chi è minacciato,
più guerre di riconquista mirate) senza rendere il mondo più bellicoso né più passivo.

**Anomalie analizzate.**

1. *Nessuno Stato nasce o scompare in 10 campagne.* Nessuna indipendenza, secessione, unificazione, annessione o
   dissoluzione. Già in ED-3.7B (riepilogo: `independence:too_weak=7257`, `independence:could=4`): i movimenti
   d'indipendenza valutano spesso e sono quasi sempre troppo deboli. Le 12 liberazioni registrate sono province
   restituite a Stati esistenti, non Stati nuovi. Non corretto in questa fase: renderle più facili vorrebbe dire
   calibrare ED-3.2B, non integrare; e il brief vieta di forzare eventi. Le prove d'integrazione di uno Stato nuovo
   (identità, araldica, corte, trattati, piano, riconoscimenti) restano quindi quelle forzate dei test di ED-3.3 e
   ED-3.8.
2. *Nessuna alleanza rotta.* Già in ED-3.7B («38 alliances made, 0 broken» in 50 anni). La regola nuova (lasciare
   l'alleato diventato la minaccia) non è mai scattata da sola: un alleato ha di solito buona opinione, e la minaccia
   richiede ostilità. Le alleanze finiscono solo con la fine di uno Stato, mai avvenuta.
3. *Insurrezioni e guerre civili rare*, concentrate in due semi. Nel seme 777 il Marocco marinide ne ha cinque in
   due anni (1462–1464): tre vittorie dei ribelli, due compromessi. Il rapporto «forze ribelli all'89800%» della
   cronaca è corretto: lo Stato non aveva uomini in patria (divisore minimo 1).
4. *Molte estinzioni dinastiche*: 112–133 in 50 anni, 251–256 in 100; 22–27 Stati ne hanno tre o più. Viene dal
   sistema delle corti (Fase 5), non toccato da ED-3.8; non confrontato con ED-3.7B, il cui riepilogo non le conta.
5. *Nessun regime cambiato tre volte* nello stesso Stato.
6. *Guerre senza fine*: nessuna.

## G. Determinismo

| # | Controllo | Prova | Esito |
|---|---|---|---|
| 1 | Stesso seme, stesso risultato | `Continuity38.TwoRunsOfTheSameSeedAreTheSameWorldWithTheSamePlans`; `Chronicle37.TheSameSeedGivesTheSameHistoryAndTheIndicesRebuildAlike` | superato |
| 2 | Due esecuzioni complete | benchmark A/B: 10 esecuzioni di 1826 giorni per binario, un solo checksum per binario (`95ac5c82b9d377f2` per ED-3.8) | superato |
| 3 | Salvataggio in una campagna normale | `Continuity37B.ASeedSavedAndLoadedAgainAndAgainIsTheGameNeverSaved` (semi 1444, 7, 2026, 8 caricamenti ciascuno); 10 campagne salvate e ricaricate alla fine | superato |
| 4 | Durante una guerra | `Continuity37B.AWarDeclaredBeforeTheSaveGoesOnTheSame`; momenti «war» del test precedente | superato |
| 5 | Durante una rivolta | forzato: `Continuity38.ForcedASaveDuringARevoltInArmsGoesOnTheSame`; **organico**: seme 777, salvato il 1462-11-22 in piena guerra civile marinide (guerra civile attiva, un movimento in guerra civile, un'insurrezione), continuato 60 giorni: checksum `b2f550a619b0d4fd` uguale alla partita mai salvata | superato |
| 6 | Durante una successione | momenti «succession» di `Continuity37B.ASeedSavedAndLoadedAgainAndAgain…` | superato |
| 7 | Durante un'indipendenza | forzato: `Continuity38.ForcedASaveDuringAWarOfIndependenceGoesOnTheSame`; nessuna indipendenza organica disponibile | superato, con riserva |
| 8 | Continuità dei piani | `Continuity38.PlansAndRelationsComeBackWholeAfterLoading` (obiettivo, bersaglio, date, fattori) | superato |
| 9 | Continuità delle relazioni | stesso test: opinione (memoria compresa) e fiducia di ogni coppia ricordata | superato |
| 10 | Cronaca identica dopo il caricamento | `Continuity37B.TheChronicleComesBackWholeAndIndexingAgainChangesNothing`; `Chronicle37.AGameContinuedAfterLoadingIsTheSameGameWithItsChronicle` | superato |

I test di ED-3.7B girano ora con il motore completo, strategia compresa.

**Controlli tecnici chiesti.**

- Salvataggi di formato 34: se ci sono eserciti in marcia, il caricamento dà l'avviso non bloccante «salvataggio di
  formato 34: i percorsi degli eserciti in marcia non erano salvati, alcuni eserciti possono ricalcolare la rotta»,
  mostrato nella notifica di caricamento già esistente (`Continuity37B.AFormat34SaveLoads…` lo verifica). Un
  salvataggio di formato 35 non lo dà (`Continuity38.AFormat35SaveLoadsAndItsPlansAreChosenAgain`).
- Salvataggio durante una rivolta: riga 5.

Tutte le prove di salvataggio usano cartelle temporanee; i salvataggi del proprietario non sono stati toccati.

## H. Performance

Macchina del proprietario (Windows 11, binari Release), macchina scarica salvo dove detto. Dati grezzi:
`artifacts/phase-ed-3.8/bench_ab_1826.json` (script `bench_ab.ps1`), `bench_strategy_1826.json`,
`bench_strategy_18263.json` (test `BenchStrategy38.MemoryDecisionsSaveAndLoad`, 5 ripetizioni per misura).

**Simulazione, ED-3.7B contro ED-3.8** (`aeternum_sim run`, seme 1444, 1826 giorni, esecuzioni alternate, tempo del
processo intero comprese mappa e regole):

| Misura | ED-3.7B mediana (min–max) | ED-3.8 mediana (min–max) | Differenza |
|---|---|---|---|
| esecuzione semplice (s) | 14,79 (14,36–14,84) | 15,36 (15,29–15,45) | +3,9 % |
| con salvataggio e caricamento al giorno 1826 (s) | 17,23 (16,92–18,51) | 18,26 (17,85–19,60) | +6,0 % |
| memoria di picco, semplice (MB) | 411,9 (411,8–412,0) | 412,0 (412,0–412,1) | +0,1 MB |
| memoria di picco, con salvataggio (MB) | 507,2 (506,8–507,3) | 508,7 (508,6–509,0) | +1,5 MB |

Un solo checksum per binario in tutte e dieci le esecuzioni, con o senza salvataggio.

**Decisioni dell'IA** (`weigh_goals`, tutti gli obiettivi pesati per gli Stati indicati, nello stesso istante):

| Stati | dopo 5 anni (ms, mediana [min–max]) | dopo 50 anni |
|---:|---|---|
| 64 | 11,2 [10,5–12,1] | 10,6 [10,3–12,0] |
| 129 | 23,2 [22,1–28,3] | 20,6 [20,3–22,4] |
| 259 | 44,1 [42,0–52,5] | 44,6 [43,7–48,0] |

Crescita lineare con il numero di Stati (circa 0,17 ms per Stato) e indipendente dall'età della campagna. La revisione
di tutti i 259 Stati insieme (caso peggiore, mai reale: ogni mese rivede circa un dodicesimo degli Stati più quelli
con fatti nuovi) costa 43,1 ms a 5 anni e 45,4 ms a 50 anni.

**Memoria strategica:**

| Misura | dopo 5 anni | dopo 50 anni |
|---|---|---|
| eventi della cronaca | 766 | 3406 |
| coppie ricordate / fatti | 40 / 112 | 91 / 390 |
| ricostruzione completa dalla cronaca (ms, mediana [min–max]) | 0,066 [0,058–0,145] | 0,257 [0,247–0,515] |
| interrogazione di tutte le coppie (ms) | 0,004 [0,004–0,005] | 0,010 [0,010–0,012] |
| per interrogazione (µs) | 0,09 | 0,11 |
| occupazione stimata (dai contenitori, senza contare l'allocatore) | 8,7 KB | 21,9 KB |

**Salvataggio e caricamento** (stessa campagna, in memoria del processo):

| Misura | dopo 5 anni | dopo 50 anni |
|---|---|---|
| salvataggio (ms, mediana [min–max]) | 1439 [1388–1490] | 2419 [2372–2524] |
| caricamento (ms) | 1203 [1174–1255] | 2011 [1988–2050] |
| file | 23,5 MB | 42,2 MB |
| piani nel file | 43 KB | 43 KB |

ED-3.7B aveva misurato la sua campagna di 30 anni (36,0 MB): salvataggio 1917 ms, caricamento 1615 ms. Le campagne
hanno durata diversa: per megabyte, 53 contro 57 ms di salvataggio e 45 contro 48 ms di caricamento, stesso ordine.
I piani sono lo 0,1 % del file; la memoria non è salvata e la sua ricostruzione costa meno di un millisecondo.

**Campagne di 50 e 100 anni** (misure singole, da `aeternum_sim run`, nessuna ripetizione):

| Campagna | Tempo | ms per giorno |
|---|---|---|
| 50 anni, semi 42, 99, 314, 777, 1066, 4096 | 342–369 s | 18,6–20,2 |
| 50 anni, seme 1 (in parallelo con una compilazione: non rappresentativo) | 720 s | 39,4 |
| 50 anni, seme 1444, nel processo del benchmark | 335 s | 18,3 |
| 100 anni, semi 1444, 7, 2026 (forse in parallelo con compilazioni della fase: macchina scarica non garantita) | 882–899 s | 24,2–24,6 |
| ED-3.7B, 50 anni, seme 1444, con `--report` (osservatore giornaliero in più) | 384 s | 20,7 |

Il confronto delle campagne lunghe con ED-3.7B non è a parità di condizioni (un solo seme comune, l'esecuzione di
ED-3.7B con il rapporto acceso): il confronto valido è quello a 1826 giorni sopra, +3,9 %.

## I. Test

Tutte le esecuzioni sono successive all'ultima modifica del codice e dei test, una alla volta (mai due suite in
parallelo).

| Passo | Esito |
|---|---|
| build CI pulita (`cmake --build build/ci --clean-first`, Clang con `-Werror`) | riuscita, 363 s, 0 avvisi del progetto (gli unici avvisi sono di SDL3, dipendenza esterna) |
| suite CI completa (`build/ci/bin/aeternum_tests.exe`) | **1705 test eseguiti: 1695 superati, 10 saltati, 0 falliti, 0 disattivati** |
| build Release pulita (`cmake --build build/release --clean-first`) | riuscita, 431 s, 0 avvisi del progetto |
| suite Release completa (`build/release/bin/aeternum_tests.exe`) | **1705 test eseguiti: 1695 superati, 10 saltati, 0 falliti, 0 disattivati**, 1010 s |

La suite CI ha impiegato 38 357 s di tempo reale invece dei circa 1030 abituali: il calcolatore è quasi certamente
andato in sospensione durante la notte. L'esito non ne dipende.

**I 10 test saltati**, tutti per scelta e uguali nelle due suite:

| Test | Motivo |
|---|---|
| `bench_rebellion.cpp`, `bench_rebellion_balance.cpp`, `bench_state_formation.cpp`, `bench_heraldry.cpp`, `bench_territory.cpp`, `bench_diplomacy.cpp`, `bench_chronicle.cpp` | benchmark di ED-3.2, 3.2B, 3.3, 3.4, 3.5, 3.6, 3.7: partono solo con la loro variabile `AETERNUM_ED3x_BENCH` |
| `bench_strategy.cpp` (nuovo) | benchmark di ED-3.8: parte solo con `AETERNUM_ED38_BENCH`; eseguito a parte per la sezione H |
| `Continuity37B.ProbeFirstDivergenceAfterLoading` | sonda diagnostica, solo con `AETERNUM_CONTINUITY_PROBE=1` |
| `test_environment.cpp` (GRIB) | serve un campione GRIB esterno, `AETERNUM_GRIB_SAMPLE` |

**Test nuovi** (`tests/test_strategy.cpp`, 17): `Strategy38` (11: memoria come funzione pura della cronaca;
decadimento senza cancellazione; consolidare, sopravvivere, recuperare scelti per il motivo giusto; tenuta e cambio
del piano; nessuna guerra d'iniziativa per chi consolida; nemico ricordato più debole come bersaglio; pace più dura;
trattativa più rapida con i ribelli; alleato divenuto minaccia lasciato) e `Continuity38` (6: due esecuzioni dello
stesso seme; piani e relazioni dopo il caricamento; salvataggio durante una rivolta e durante una guerra
d'indipendenza; salvataggio di formato 35; trattato oltre il termine prima del primo del mese). Più il benchmark
`BenchStrategy38`.

**Test esistenti aggiornati, nessuno disattivato:**

- `EngineComposition.NoSystemOfTheEngineIsLeftOutOfTheCanonicalList`: 37 → 38 sistemi (il nuovo `strategy`).
- `Chronicle37.RecordingTheHistoryChangesNothingInTheSimulation`: l'invariante di ED-3.7 («registrare la cronaca non
  cambia nulla») vale ora con la strategia spenta, ed è verificato così; con la strategia accesa la cronaca è per
  progetto la fonte della memoria, e il test verifica che senza cronaca gli Stati non ricordano nulla.
- `Continuity37B.AFormat34SaveLoadsAndARouteThatDoesNotFitIsFoundAgain`: verifica anche l'avviso per i salvataggi di
  formato 34.

Prima delle correzioni la prima suite CI completa aveva dato 1705 eseguiti, 1693 superati, 10 saltati, 2 falliti:
erano esattamente i due test aggiornati qui sopra.

## J. Problemi residui

**Bloccanti:** nessuno.

**Importanti:**

1. Prova manuale dei 23 controlli della cronologia non eseguita dal proprietario.
2. Nessuna nascita né scomparsa di Stati nelle campagne organiche (preesistente, sezione F.1): le funzioni ci sono e
   sono provate dai test, ma il mondo da solo non le usa.
3. Nessuna alleanza rotta da sola (preesistente, sezione F.2).
4. Piani e memoria non visibili nel gioco: il giocatore non vede perché uno Stato agisce così.

**Minori:**

1. Nessun sistema di conoscenza (sezione C).
2. Estinzioni dinastiche frequenti (sezione F.4), da verificare nella fase delle corti.
3. I contatori diagnostici non sono salvati: dopo un caricamento ripartono da zero (solo diagnostica, nessun effetto
   sul gioco).
4. Corretto in questa fase, preesistente da ED-3.6: la validazione dei trattati chiamava «scaduto ma ancora in
   vigore» un trattato oltre il termine prima del primo del mese, che è quando la diplomazia lo chiude; un tale
   salvataggio non si ricaricava. Trovato dalla campagna 4096 (pace di Joseon e Jurchen scaduta il 31 dicembre 1493,
   giorno del salvataggio). Test: `Continuity38.ForcedATreatyPastItsTermBeforeTheFirstOfTheMonthSavesAndLoads`.

## K. Chiusura Macrofase 3

Le fasi ED-3.1–3.8 formano ora un solo ecosistema:

| Fase | Sistema | Come entra nella strategia |
|---|---|---|
| ED-3.1 | statualità | identità, fondazioni (fatto N) |
| ED-3.2 / 3.2B | ribellioni | insurrezioni e guerre civili (Q, C, E); obiettivo «consolidare»; soglia di trattativa |
| ED-3.3 | Stati dinamici | nascita e fine, piani tolti agli Stati finiti |
| ED-3.4 | araldica | — (solo cronaca) |
| ED-3.5 | territorio | province perse e guadagnate (L, G, P), rivendicazioni: «recuperare», «ricostruire» |
| ED-3.6 | diplomazia e riconoscimenti | violazioni (V), riconoscimenti rifiutati (R), fiducia, alleanze |
| ED-3.7 / 3.7B | cronaca e continuità | fonte unica della memoria |
| ED-3.8 | strategia | obiettivi che orientano le decisioni esistenti |

Ciò che la Macrofase 3 lascia aperto: un mondo che da solo non fa nascere né morire Stati; alleanze che non si
rompono; nessuna interfaccia per memoria e piani; la prova manuale della cronologia. Nessuna fase successiva è stata
iniziata.
