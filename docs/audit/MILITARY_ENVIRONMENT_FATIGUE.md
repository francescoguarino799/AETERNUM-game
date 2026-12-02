# AETERNUM — E4.2: fatica operativa, ritmo di marcia e recupero (4 novembre 2026)

La fatica è un numero dell'esercito, separato da morale, uomini, rifornimenti e clima. Rallenta la marcia e il recupero del morale, e nient'altro. Non causa perdite. Attrito climatico (E4.3), preparazione invernale (E4.4) ed effetti sugli assedi (E4.5) non esistono.

**Convenzioni:** [M] misurato; [T] verificato da un test; [L] letto nel codice; [F] letto su una fonte; [P] parametro provvisorio.

## 1. Audit [L]

| Parte | Stato prima di E4.2 | Scelta |
|---|---|---|
| `leg_progress` (E4.1) | miliardesimi del tratto, avanza secondo le condizioni del giorno | riutilizzato: una velocità più bassa o più alta si riflette da sola |
| `LegCost` (E4.1) | geografia × altitudine × clima + attraversamento | la fatica ne legge un solo numero, la difficoltà |
| Morale | `recover`, mensile, 25 % fuori battaglia | moltiplicato per un fattore, esattamente 1 senza fatica |
| Rifornimenti | `supply_permille`, mensile | letto soltanto, per il recupero |
| Ordini | `ArmyOrder`, azzerato alla fine di ogni ordine | il ritmo vive nell'ordine e finisce con esso |
| IA | mensile, soglia di morale `march_morale` | aggiunta una soglia di fatica e una scelta locale giornaliera del ritmo |
| Salvataggi | formato 20 | formato 21 |

## 2. Architettura

| Elemento | Modifica |
|---|---|
| `sim/army_fatigue.*` | nuovo; funzioni pure, interi in millesimi di punto |
| `Army::fatigue` | livello, giorni di marcia di fila, giorni di riposo di fila |
| `ArmyOrder::pace` | ordinaria, forzata, riposo |
| `LegTimeModel` | `difficulty_permille`, `harshness_permille`: un numero ciascuno |
| `march`, `recover`, `days_to_arrival`, `plan_route` | usano fatica e ritmo; la previsione percorre gli stessi passi della marcia |
| `set_march_pace` | nuova azione; pulsante «Ritmo» nel pannello dell'esercito, compilato ma non eseguito |
| `ai.cpp` | `choose_paces`, giornaliera; `rested` considera la fatica |
| `data/rules/military.json` | sezione `fatigue`; un valore senza classe viene rifiutato [T] |

La fatica è attiva solo con l'ambiente di E4.1: senza, la marcia resta quella di prima [T].

## 3. Formule

```
guadagno del giorno = 2,5 × (0,6 + 0,4 × distanza) × difficoltà × (1 + 0,2 × min(giorni_di_fila, 10))
                      × max(0, 1 − fatica ÷ tetto) × (2,5 se forzata)
distanza  = km coperti ÷ km normali al giorno di quell'esercito
difficoltà = geografia × altitudine × clima di E4.1, senza fiumi
tetto     = min(100, base + 20 × (difficoltà − 1)); base 60 in marcia ordinaria, 100 in forzata

recupero del giorno = R(d) × (0,5 + 0,5 × rifornimento) ÷ durezza × (0,5 se assedia), almeno 0,2
R(d)      = 3 + (6 − 3) × min(d, 4) ÷ 4, con d = giorni di riposo già fatti
durezza   = fattore climatico del terreno di E4.1 in quella provincia, almeno 1

velocità  = (1 − 0,4 × sopra(fatica; 25)) × (forzata: 1 + 0,33 × (1 − fatica ÷ 70), oltre 70 fino a 0,9)
morale    = recupero mensile × (1 − 0,6 × sopra(fatica; 25))
sopra(x; s) = (x − s) ÷ (100 − s), limitato a 0-1
```

**Un giorno di riposo azzera i giorni di fila.** Una battaglia non fa né guadagnare né recuperare.

**Niente doppi conteggi:** neve, gelo, fango, quota e terreno entrano in un solo numero già calcolato da E4.1. Fiumi esclusi: un'attesa non è una salita. Il tempo e la distanza pesano separatamente, e una marcia difficile copre meno km, quindi tre volte la difficoltà costa meno di tre volte la fatica [T].

**Composizione:** fatica a livello di esercito. Il catalogo ha solo velocità e valori di combattimento, nessun dato su carico, foraggio o animali. Un modificatore per nome sarebbe arbitrario. Fanteria e cavalleria che marciano gli stessi giorni hanno la stessa fatica; la cavalleria copre più strada [T]. Unire due eserciti dà la media pesata sugli uomini, dividerli conserva il valore [T].

**Estensione futura:** servirebbero dati su animali, carriaggi e foraggio per unità.

## 4. Ritmi

| Ritmo | Velocità | Fatica | Note |
|---|---|---|---|
| Ordinaria | normale, cala col crescere della fatica | tetto 60 in piano | predefinita |
| Forzata | +33 % da fresco; nulla a 70 punti; −10 % al massimo | ×2,5, tetto 100 | senza costi in punti: il prezzo è la fatica |
| Riposo | ferma | recupera | conserva destinazione e quota del tratto |

Il ritmo finisce con l'ordine. Un esercito senza ordini riposa già, quindi non ha un ritmo da scegliere. Ritirata e rientro forzato marciano sempre in ordinaria.

## 5. Risultati [M]

Pianura facile, 20 km al giorno:

| Giorni | Ordinaria: punti, km, velocità | Forzata: punti, km, velocità |
|---:|---:|---:|
| 1 | 2,5 / 20 / 100 % | 7,1 / 27 / 129 % |
| 3 | 8,6 / 60 / 100 % | 23,1 / 78 / 122 % |
| 6 | 19,3 / 120 / 100 % | 47,3 / 146 / 97 % |
| 10 | 33,7 / 199 / 95 % | 72,2 / 216 / 74 % |
| 20 | 52,6 / 379 / 85 % | 95,1 / 344 / 57 % |
| 60 | 59,9 / 1.037 / 81 % | 99,9 / 781 / 54 % |

La marcia forzata conviene per circa dieci giorni. Oltre diventa controproducente: dopo 20 giorni ha coperto meno strada dell'ordinaria.

Cicli di 60 giorni in marcia ordinaria:

| Marcia + riposo | Fatica finale | km totali | km al giorno | Velocità | Recupero del morale |
|---|---:|---:|---:|---:|---:|
| continua | 59,9 | 1.037 | 17,3 | 81 % | 72 % |
| 6 + 1 | 50,1 | 965 | 16,1 | 86 % | 79 % |
| 3 + 1 | 34,7 | 883 | 14,7 | 94 % | 92 % |
| 2 + 1 | 22,4 | 800 | 13,3 | 100 % | 100 % |

Recupero da 60 punti: 57,0 dopo un giorno, 25,5 dopo una settimana, 0 al dodicesimo giorno.

Sei giorni di marcia sui passi reali:

| Passo | Luglio: difficoltà, punti | Gennaio: difficoltà, punti |
|---|---:|---:|
| Gran San Bernardo | 2,85 / 38,7 | 4,86 / 54,8 |
| San Gottardo | 2,88 / 39,1 | 4,88 / 54,9 |
| Piccolo San Bernardo | 1,90 / 28,8 | 4,22 / 50,2 |
| Somport | 1,38 / 23,4 | 2,40 / 34,1 |

## 6. Fonti storiche [F]

| Fonte | Che cosa dice | Limite | Uso |
|---|---|---|---|
| Clausewitz, *On War*, V, 11, trad. Graham 1873 | giornata usuale 3 miglia; media su lunghe distanze 2, «allowing for the necessary rest days»; 4 «for a continuance»; 5 chiede una sosta di ore e 16 ore | inizio Ottocento, una sola fonte; la traduzione è dichiarata superata; il miglio è tedesco, il valore in km è una mia conversione a circa 7,5 km | `forced_speed` = 4 ÷ 3 = 1,33 |
| Clausewitz, V, 12 | «a succession of even moderate marches is certain to tell» | qualitativo | giustifica l'accumulo, non i numeri |
| Spanish Road, Wikipedia | 1.000 km; spedizioni 1567-1593 in 32-60 giorni | tabella senza fonte dichiarata; 17-31 km al giorno è un mio calcolo | ordine di grandezza |
| A. Burns, *Kabinettskriege* (blog), 2017 | 1755-1781: circa 25 km nei giorni di marcia senza ostacoli; francesi 18,9, prussiani 28,6; riposi occasionali, frequenza non indicata | fonte secondaria, campioni piccoli | ordine di grandezza |
| Marlborough 1704: blog divulgativi | tre giorni di marcia e riposo al quarto; un'altra fonte dice quarto o quinto | secondari e in disaccordo; non ho trovato le memorie di Parker né Chandler | ciclo 3 + 1 solo come caso di prova |
| B. Devereaux, *A Collection of Unmitigated Pedantry*, 2019 | grandi corpi di fanteria 8-12 miglia al giorno | riassunto divulgativo, non legato all'età moderna | controllo generale |

**Nessuna fonte dà un numero di fatica.** La scala 0-100, l'accumulo e il recupero sono scelte mie. Non ho trovato fonti del 1444-1550. I regolamenti ottocenteschi non sono trattati come universali: Clausewitz fornisce un solo rapporto, dichiarato come tale.

**Confronto con il ciclo 3 + 1:** dà 14,7 km al giorno, vicino ai circa 15 km della media di Clausewitz. È in gran parte conseguenza della base di 20 km e del ciclo stesso, non una validazione.

## 7. Parametri

26 valori: 1 storico (`forced_speed`), 13 di gioco, 12 provvisori, 0 derivati. Il dettaglio è in `data/rules/military.json`. Nessuno è tarato su una campagna storica.

## 8. Salvataggi

Formato 21. La migrazione da 20 non cambia i dati: i campi assenti valgono esercito fresco e marcia ordinaria. Il checksum include i campi solo se diversi da zero, quindi un salvataggio vecchio conserva il suo [T]. `leg_progress` si conserva [T].

## 9. IA

- Una marcia nuova parte solo sotto 50 punti.
- Da 65 punti l'esercito si ferma, se non ha nemici nella provincia, e riprende sotto 35. L'ordine resta.
- Forza la marcia solo sotto 15 punti e verso un esercito nemico.

**Limiti:** l'IA valuta portata e tempi con la velocità di un esercito fresco. Non prevede il recupero prima di scegliere un obiettivo, non pianifica soste regolari e non ragiona per stagione (E4.4). Una sosta può far perdere una battaglia che sarebbe arrivata in tempo: non è valutato.

## 10. Confronto con EU4

Pagine lette: *Land warfare* e *Army* della wiki ufficiale il 4 novembre 2026. La sezione sulla marcia forzata è segnalata come verificata alla versione 1.24, quindi può non descrivere l'ultima. La wiki non è il gioco: non l'ho provato.

| Tema | EU4, secondo la wiki | AETERNUM |
|---|---|---|
| Marcia forzata | tecnologia amministrativa 15; 2 punti militari per provincia; +50 % di velocità; niente recupero del morale durante la marcia | sempre disponibile, senza punti; +33 % che svanisce con la fatica |
| Dopo la marcia forzata | la wiki non descrive effetti | la fatica resta e chiede giorni di riposo |
| Fatica accumulata dalle marce | non descritta nelle pagine lette | livello persistente, crescente con i giorni di fila |
| Terreno e clima nello sforzo | il terreno ha un costo di movimento; l'inverno agisce su rifornimenti e attrito | la stessa marcia affatica di più dove costa di più |
| Riposo | il morale recupera ogni mese; non è descritto un riposo dalla marcia | recupero giornaliero, maggiore nelle soste lunghe |
| Morale | 15 % al mese più modificatori | 25 % al mese, ridotto dalla fatica |
| Addestramento | sistema proprio; a drill massimo +20 % di velocità | non presente |
| Attrito | legato ai rifornimenti e all'inverno | separato: la fatica non causa perdite |

**Decisioni nuove per il giocatore:** quando fermarsi senza perdere l'ordine; se spendere la freschezza in una marcia forzata breve, sapendo che oltre dieci giorni non conviene; se attraversare un passo d'inverno e arrivare stanco; se unire truppe fresche a un corpo stanco.

## 11. Limiti

- **Continuare a marciare resta redditizio:** su 60 giorni la marcia continua copre 1.037 km contro 883 del ciclo 3 + 1. Il prezzo è una velocità dell'81 % invece del 94 % e un recupero del morale del 72 % invece del 92 %, ma la fatica non ha ancora effetti in battaglia. Senza E4.3 il riposo regolare potrebbe convenire troppo poco. Da riesaminare.
- **Effetto ridotto sulle marce brevi:** nella campagna di prova l'IA arriva a una fatica media di 0,1 punti alla fine, massimo 12,5. La fatica conta soprattutto nelle marce lunghe.
- **Previsione del percorso:** `plan_route` usa fatica e ritmo di oggi; solo `days_to_arrival` segue la fatica giorno per giorno.
- **Difficoltà sui passi:** eredita il fattore estivo alto dei passi segnalato in E4.1.
- **Assedio come recupero ridotto:** è una scelta di gioco, non tocca l'assedio.
- **Interfaccia:** pulsante e riga di fatica sono compilati, non eseguiti.
