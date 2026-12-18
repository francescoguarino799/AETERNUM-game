# Intelligenza artificiale

Diplomazia (pace, alleanze, guerre; dalla fase delle dinastie anche patti,
matrimoni e proposte al giocatore, con i tratti dei sovrani): vedi
[diplomacy.md](diplomacy.md), sezione «IA diplomatica». Gli eventi di corte in
Lua sono in [scripting.md](scripting.md).

Macrofase 7, primo livello (economia); IA militare di base dalla Macrofase 4
(fase 4.4A). `src/sim/ai.*`.

L'IA governa gli Stati che il giocatore non controlla. Usa le stesse azioni e
gli stessi controlli dei requisiti del giocatore (`sim::can_*`) e non cambia lo
stato con altri mezzi: nessun bonus nascosto. Ogni decisione è una regola sullo
stato della campagna, presa in un ordine fisso (Stati per sigla, province per
sviluppo e poi per id): la stessa partita prende sempre le stesse decisioni
(test `EconomicAiInvestsRepaysAndLeavesThePlayerAlone`,
`EconomyBalance.AiInvestsOnlyWithoutDebtAndWithinItsHorizon`).

## Economia (ogni mese, dopo la chiusura dei conti)

1. Rimborsa i prestiti finché il tesoro lo consente (non prende mai prestiti
   volontari: i soli debiti dell'IA sono i prestiti forzati di un disavanzo).
2. Se la stabilità scende sotto −2, abbassa le tasse di un livello.
3. Se non ha debiti, tiene una riserva di 24 mesi di entrate e con il denaro in
   più investe nella provincia meno sviluppata (un investimento al mese), ma
   solo se quel punto si ripaga entro 240 mesi (`development_gain`).

Perché 24 mesi e 240 mesi (Macrofase 3, fase 3.1, `docs/economy.md`): con la
riserva di 12 mesi lo sviluppo mondiale cresceva del 22 % in cinque anni; con
24 cresce del 14 % e raggiunge lo stesso limite (+40 %, dove i punti non si
ripagano più entro 20 anni) in modo graduale. Lo stesso limite impedisce all'IA
di comprare punti in perdita.


## Esercito (ogni mese, dopo l'economia; fase 4.4A)

`install_military_ai`, parametri in `AiMilitaryPolicy`. Stesse funzioni del
giocatore (`can_recruit`, `recruit`, `merge_armies`, `hire_commander`,
`order_move`, `disband`); lo Stato del giocatore non viene mai toccato. Gli
Stati, gli eserciti e le province sono visitati in ordine fisso.

1. **Disavanzo in pace**: se il saldo previsto è negativo, scioglie l'esercito
   più piccolo.
2. **Reclutamento**: al massimo un reggimento di fanteria al mese, nella
   capitale (o nella provincia propria più sviluppata), fino all'obiettivo:
   tutto il limite in guerra, un quarto in pace. Solo se dopo il nuovo
   mantenimento (compresi gli addestramenti in corso) il saldo resta almeno il
   20 % delle entrate e il tesoro vale almeno il doppio del prezzo.
3. **Unione** degli eserciti dello Stato fermi nella stessa provincia.
4. **In guerra**: dà un comandante libero a ogni esercito che ne è privo,
   assumendolo se il tesoro vale almeno 4 volte il costo; gli eserciti riposati
   (morale ≥ 50 %) restano in una provincia nemica che possono occupare,
   altrimenti marciano verso l'esercito nemico più vicino o, se non ce n'è,
   verso la provincia nemica occupabile più vicina (entro 90 giorni, Dijkstra
   sulla rete terrestre). Le capitali richiedono un assedio, non simulato:
   non sono un obiettivo.
5. **In pace**: gli eserciti fuori dai propri confini tornano a casa.

L'IA militare non dichiara guerre e non fa la pace: combatte le guerre che ci
sono. Le decide l'IA diplomatica ([diplomacy.md](diplomacy.md)). Test
`LandWarfare.MilitaryAiRecruitsWhatItCanPayAndFights`.

## Strategia e memoria storica (ogni mese, prima della diplomazia; ED-3.8)

Modulo `sim/strategy`, regole in `data/rules/strategy.json`, rapporto
[ED_3_8_INTEGRATION_REPORT.md](reports/ED_3_8_INTEGRATION_REPORT.md).
Non è un secondo motore: gli obiettivi aprono o chiudono porte e spostano
soglie nelle decisioni che esistono già (IA diplomatica, IA dei trattati,
pace strutturata, risposta del governo alle rivolte). Ogni azione passa per
le stesse funzioni e gli stessi controlli del giocatore. Nessun numero
casuale è estratto qui.

- **Memoria** derivata dalla cronologia (ED-3.7), mai salvata: si ricostruisce
  dagli eventi salvati, nell'ordine dei loro identificativi. Ogni Stato ricorda
  solo i fatti a cui ha preso parte: guerre combattute contro un altro Stato,
  guerre combattute dalla stessa parte, province perse e guadagnate,
  violazioni subite, riconoscimenti rifiutati o revocati, e della propria
  storia guerre civili, cambi di regime, estinzioni della dinastia, rivolte,
  province cedute per trattato, fondazione o indipendenza. Il peso di un fatto
  cala con l'età (`H / (H + età)`, con `H` = 25 anni: metà a 25 anni, un terzo
  a 50) senza mai arrivare a zero; un evento maggiore o epocale conserva il
  10 %. Nell'opinione compare come voce «memoria storica» (tra −60 e +30). Le
  violazioni restano pesate dalla fiducia di ED-3.6, non due volte.
- **Obiettivo** di ogni Stato, salvato (formato 36): consolidamento interno,
  sopravvivenza, ricostruzione, recupero dei territori, contenimento di un
  rivale, espansione, difesa dei confini. Rivisto una volta l'anno nel mese
  dello Stato, o prima se nella sua memoria entra un fatto nuovo; dura almeno
  24 mesi salvo emergenza (sopravvivenza o consolidamento con punteggio ≥ 700)
  e cambia solo se il nuovo obiettivo supera il vecchio, ripesato, di 120.
- **Effetti**: consolidamento, sopravvivenza e ricostruzione vietano le guerre
  scelte (non le difese né le indipendenze); il recupero mette per primo tra i
  bersagli validi lo Stato che tiene le province rivendicate o perse e alza la
  probabilità di guerra contro di lui; tra gli altri bersagli un nemico
  ricordato sembra più debole (solo nella scelta: la sostenibilità si giudica
  sulle forze reali); sopravvivenza e contenimento accettano alleati meno graditi
  e preferiscono chi teme lo stesso Stato; chi deve consolidare, sopravvivere o
  ricostruire accetta prima la pace e tratta prima con i ribelli; un alleato
  diventato la minaccia dell'obiettivo può essere lasciato, alle condizioni di
  durata e di pace già previste.
- **Diagnostica**: le decisioni vanno nella telemetria del laboratorio
  (`aeternum_sim lab --telemetry`, sottosistema `strategy`) e nei contatori di
  `aeternum_sim run` (riga `strategy:`); il piano salvato porta il motivo e i
  fattori con cui è stato scelto. La cronologia pubblica non registra le
  valutazioni interne.
