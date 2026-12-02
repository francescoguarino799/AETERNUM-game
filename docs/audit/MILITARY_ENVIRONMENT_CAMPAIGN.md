# E4.4: costi di campagna, quartieri, preparazione e IA stagionale

Codice: `src/sim/army_campaign.*` (formule pure), `src/sim/military.cpp` (integrazione),
`src/sim/ai.cpp` (scelte). Parametri: `data/rules/military.json`, `campaign`.
Test: `tests/test_army_campaign.cpp`. Sintesi per chi usa il sistema:
[docs/military.md](../military.md), «Campagne: costi, quartieri e preparazione».

## Cosa esisteva e cosa non è stato duplicato

| Voce | Dove | E4.4 |
|---|---|---|
| Paga | `Ledger::military`, per reggimento | invariata; nessun moltiplicatore |
| Razioni | requisizione di grano, 10 t/1000 uomini/mese, gratuita | invariata; le provviste coprono solo ciò che manca |
| Fame | logoramento mensile, causa «supply» | invariata |
| Freddo e caldo | `exposure_day` (E4.3) | stessa funzione: riduzioni di severità e vulnerabilità come argomenti |
| Fatica | `add_rest_day` (E4.2) | stessa funzione: moltiplicatore di recupero |
| Difficoltà del terreno | `harshness_permille` (E4.1) | letta, non ricalcolata |
| Riparo in terre amiche | `shelter_*` (E4.3) | resta; insieme a quartieri e preparazione non supera `max_offset` |

Nessun bene nuovo, nessuna valuta nuova, nessun edificio. La cavalleria paga già i cavalli nel
mantenimento ordinario: si aggiunge solo il foraggio immagazzinato quando manca il pascolo.

## Formule

Quantità al mese. `S_f` e `S_c` sono le severità di freddo e caldo di E4.3 (0-3 e 0-2), calcolate
da minima e massima del giorno. Il prezzo è quello del mercato della provincia; senza mercato, il
prezzo base di `goods.json`.

```
pascolo    P = clamp((media - 2 °C) / 8 °C, 0, 1) x (1 - neve) x (1 - siccità)
legna      = 3 t x S_f x uomini/1000                     al prezzo del legno, dalle scorte
stoffa     = 0,05 x S_f x uomini/1000                    al prezzo della stoffa, dalle scorte
foraggio   = 5 t x cavalieri/1000 x (1 - P)              al prezzo del grano, senza scorte
acqua      = 0,05 d.c. x S_c x uomini/1000               solo denaro
trasporti  = razione x uomini/1000 x (H - 1) x prezzo del grano x 0,2     H = durezza del luogo (E4.1)
alloggio   = 0,1 d.c. x uomini/1000 x (1 + 0,5 x eccesso)                 solo nei quartieri
spazio     = min(1, sviluppo x 300 / uomini)
eccesso    = 1/spazio - 1, al massimo 4 (oltre cinque volte la capienza non peggiora)
```

Nei quartieri, con pieno spazio: legna ×0,7, foraggio ×0,7, trasporti ×0,5, recupero fatica ×1,5,
severità −0,75 al freddo e −0,5 al caldo. Tutti i vantaggi scalano con lo spazio.

Preparazione per 1000 uomini: freddo 0,4 di stoffa + 1 t di legna, severità −0,5; caldo 0,15 d.c.,
severità −0,5; provviste 2 mesi di razione. Svanisce di 0,1 al mese. Tetto complessivo di riduzione
2,25: sotto la severità massima, quindi il freddo peggiore colpisce sempre.

Forniture mancate: `provided` < 1 aumenta fino a +50 % la velocità di esposizione al freddo del mese
dopo. Le perdite restano registrate come «freddo».

## Costi su dati reali

`aeternum_sim campaign`: 10 000 uomini di cui 2000 a cavallo, fermi, clima di riferimento, prezzi
base. Paga di confronto: 6,4 d.c./mese. Valori in d.c./mese.

| Provincia | Gennaio | Aprile | Luglio | Ottobre |
|---|---|---|---|---|
| Västmanland | 1,07 | 1,06 | 0,05 | 0,29 |
| Novgorod | 1,49 | 1,17 | 0,02 | 0,47 |
| Mosca | 1,58 | 1,14 | 0,05 | 0,30 |
| Baviera | 0,88 | 0,47 | 0,03 | 0,11 |
| Torino | 0,88 | 0,52 | 0,03 | 0,09 |
| Aosta | 2,42 | 1,59 | 0,08 | 0,76 |
| Siviglia | 0,09 | 0,05 | 0,57 | 0,01 |
| Aswan | 0,40 | 0,57 | 1,04 | 0,66 |
| Bassora | 0,22 | 0,43 | 1,40 | 0,70 |
| Assam | 0,21 | 0,09 | 0,39 | 0,16 |
| Pará | 0,39 | 0,40 | 0,02 | 0,12 |
| Jacuzia | 4,75 | 2,11 | 0,02 | 1,73 |

La primavera costa soprattutto per il terreno saturo (trasporti) e la mancanza di pascolo; l'estate
è economica nei climi temperati e cara in quelli caldi e aridi; Pará e Assam seguono le piogge, non il
calendario europeo.

## IA

`weigh_season` confronta:

```
costo    = uomini x perdita attesa x 0,01 d.c. + spese extra mensili x giorni/30   (al massimo 180 giorni)
beneficio = sviluppo dell'obiettivo x 0,5 d.c. x (3 se difende) x (1 + ricchezza)
ricchezza = clamp(tesoro / reddito annuo, 0, 1)
sostenibile = tesoro >= 3 mesi di spese extra (chi difende prosegue comunque)
```

Ordine: preparazione se risparmia più di quanto costa; continuare o rallentare (costo oltre il 70 %
del beneficio) se conviene; altrimenti quartieri o ritirata se la posizione costa uomini, altrimenti
fermarsi. Un esercito senza linee di rifornimento non si ferma: ripiega. La perdita attesa viene da
`exposure_day` applicata a una copia dell'esercito sul clima previsto. Nessun parametro dipende dal
nome o dal luogo dello Stato.

Vengono prima e non cambiano: occupazione in corso, assedi, rientro forzato, morale e fatica. La
scelta dell'obiettivo resta quella di prima: la stagione decide solo se partire.

In pace: entra nei quartieri se le perdite attese superano l'alloggio, ne esce quando non ne prevede
più. Il deficit dovuto al solo conto di stagione non scioglie un esercito, salvo che il tesoro non
possa reggerlo per 3 mesi.

## Simulazioni comparative

`world_1444`, 20 anni (7300 giorni), 3 seed, confronto con `--without-campaign`. Build Release.
Invarianti: 239 mesi, 0 violazioni in ogni corsa.

| Misura | 1444: E4.3 → E4.4 | 7: E4.3 → E4.4 | 99: E4.3 → E4.4 |
|---|---|---|---|
| Perdite in battaglia | 75 800 → 75 348 | 98 898 → 89 518 | 63 919 → 52 076 |
| Perdite per fame | 117 864 → 123 878 | 140 988 → 162 937 | 117 175 → 101 546 |
| Perdite per freddo | 9568 → 6900 | 8863 → 5514 | 8491 → 7352 |
| Perdite per caldo | 1411 → 1573 | 2714 → 3101 | 3932 → 2847 |
| Uomini in armi a fine corsa | 245 214 → 227 948 | 239 004 → 214 871 | 248 274 → 241 613 |
| Uomini congedati | 66 775 → 64 107 | 72 680 → 98 541 | 36 646 → 59 278 |
| Province occupate | 277 → 291 | 359 → 414 | 312 → 265 |
| Capitali prese | 7 → 8 | 5 → 6 | 6 → 6 |
| Assedi vinti | 7 → 8 | 5 → 6 | 6 → 6 |
| Guerre iniziate | 25 → 26 | 34 → 33 | 28 → 27 |
| Mesi-esercito in terra nemica | 516 → 576 | 701 → 739 | 595 → 490 |
| Stati con prestiti, E4.4 | 0 | 1 | 0 |
| Bancarotte, E4.4 | 0 | 0 | 0 |

Scelte dell'IA in guerra con un obiettivo, E4.4:

| Scelta | 1444 | 7 | 99 |
|---|---|---|---|
| Continua | 771 | 1031 | 657 |
| Rallenta | 13 | 18 | 14 |
| Si ferma | 22 | 29 | 20 |
| Quartieri | 13 | 20 | 12 |
| Si prepara | 0 | 4 | 2 |
| Si ritira | 2 | 2 | 0 |

Spesa di campagna su un anno, seed 1444, 12 chiusure dal 1464: media 6,6 d.c./mese per tutti gli Stati,
contro circa 138 di paga (4,8 %) e 930 di reddito (0,7 %). Massimo 14,4 (febbraio, con 8,8 di alloggio).

Riproducibilità: con `--without-campaign` i checksum a 20 anni coincidono con quelli di E4.3
(`e9f7cfb34b355148`, `8fa19ff2781162e3`, `c43ebfd8e4ae22ca`); `--distance-only` resta `4b79cfb8bfdf86b8`.
Tempo per giorno: da circa 10,4 a circa 10,8 ms, +4 %.

## Lettura e limiti di E4.4

Questa sezione e quelle sopra descrivono E4.4. Dove E4.4.1 le corregge, vale la sezione «E4.4.1» in fondo.

- Tre seed non separano l'effetto dal caso: l'aumento dei congedi di E4.4 (+36 %, +62 %) ne era
  l'esempio, come mostra E4.4.1 su 10 seed.
- I trasporti sono la voce maggiore della spesa reale, e dipendono dalla sola quota provvisoria
  `transport_share`.
- Nessuna tariffa ha una fonte: tutte sono scelte di gioco o valori provvisori, a parte prezzi e
  razioni derivati da `goods.json` e il valore di un uomo derivato dal costo di reclutamento.
  Nessun parametro è classificato «supportato da letteratura».
- Il conto viene pagato con un mese di ritardo.
- Righe e pulsanti dell'interfaccia sono compilati ma non sono stati provati nel gioco grafico.
- Umidità e vento non sono usati: il caldo resta la sola temperatura dell'aria. Nessuna malattia.

## E4.4.1: diagnosi e correzioni

Tabelle complete: [20 anni, 10 seed](../reports/campaign/20-anni-10-seed.md) e
[50 anni, 3 seed](../reports/campaign/50-anni-3-seed.md). Configurazioni: `e43` senza campagne, `e44` la
versione E4.4 finale, `new` E4.4.1. Stesse condizioni iniziali; ciò che è indicato per seed è appaiato.

### Il flusso delle spese

1. **Fabbisogno:** `needs_of` ogni giorno, un trentesimo del mese, per ogni esercito, in pace e in guerra.
2. **Risorse:** legna e stoffa sono merci vere; foraggio, acqua, trasporti e alloggio sono solo denaro.
3. **Disponibilità:** scorte della provincia, poi del mercato in terre amiche (`buy_goods`).
4. **Acquisto e pagamento:** alla chiusura del mese, a prezzo di mercato (`settle_campaign`).
5. **Bilancio:** `campaign_due`, pagato alla chiusura successiva in `Ledger::campaign`.
6. **Consumo:** legna e stoffa escono subito dalle scorte, come `foraged`.
7. **Mancanza:** `provided` basso accelera l'esposizione al freddo. **Foraggio e acqua non pagati non hanno
   conseguenze proprie:** vedi i problemi residui.

Pace e guerra differiscono solo nelle scelte dell'IA: i conti sono gli stessi.

### Cause dei congedi

Nel codice esiste una sola decisione di congedo dell'IA: in pace, con un disavanzo, l'esercito più piccolo.
Non ne esistono altre per limiti militari o eventi politici.

**L'aumento di E4.4 non era reale.** Su 10 seed, e44 meno e43: −3519 uomini in media (−5,4 %), deviazione
standard delle differenze 16.448, errore standard 5201, 3 seed in aumento e 7 in calo. I valori di partenza variano
da 36.646 a 86.679 tra seed della stessa configurazione. I tre seed di E4.4 erano un campione troppo piccolo.

**Causalità.** Spegnendo solo le bollette (`--campaign-no-bills`) la differenza da e43 è −2614 uomini; spegnendo
solo l'IA stagionale (`--campaign-no-season-ai`) è −379, entrambe a segni misti. Non è dimostrato che bollette o IA
stagionale aumentino i congedi.

**Il difetto reale, già in E4.3.** Il registro mostra, per e43:

| Fatto | Uomini per corsa | Quota |
|---|---:|---:|
| Motivo: piano di rinforzi del mese | 74.054 | 99 % |
| Motivo: disavanzo strutturale | 700 | 1 % |
| Entro 3 mesi dalla fine di una guerra | 58.859 | 79 % |
| Ultimo esercito dello Stato | 62.931 | 84 % |

Dopo una guerra il piano di rinforzi di un mese portava il saldo sotto zero, e lo Stato scioglieva l'esercito che
stava per rinforzare, spesso l'unico, per poi ricostruirlo. Questa è una correlazione solo in parte: la causa è
dimostrata dal codice, perché il piano viene comunque annullato da `close_month` se il tesoro non può pagarlo, e
dalla prova: con la regola corretta i congedi passano da 22,4 a 0,4 eserciti per corsa e nessuno Stato entra in crisi.

Il registro è ora la misura esatta. Il rapporto militare deduce i congedi per esclusione: in e43 ne sottostima circa
il 13 %, attribuendoli alla battaglia se nella provincia se ne è combattuta una; in `new` ne attribuisce fino a 1104
uomini a congedi inesistenti (eserciti scomparsi per altre vie, non isolate).

### Altri difetti verificati e corretti

| Difetto | Correzione |
|---|---|
| L'IA conosceva in anticipo le anomalie climatiche future | `forecast_day` dalla sola climatologia |
| La proiezione ignorava il riparo per chi resta in terre amiche | Riparo incluso: ingressi nei quartieri da 288 a 78 per corsa |
| Dividendo un esercito si aggirava la capienza dei quartieri | Capienza condivisa dalla provincia |
| `merge_armies` toglieva sempre i quartieri | Restano se c'erano entrambi |
| Il reparto separato non riceveva provviste e preparazione | Ripartizione per uomini e conservazione del livello |
| Con il tesoro vuoto i quartieri restavano gratis | Finiscono quando non si possono pagare |
| Stato senza province: conto accumulato senza fine | Senza bilancio non compra |
| Provviste di un esercito sciolto perdute | Tornano alle scorte, in pareggio con l'equazione dei beni |
| Preparazione impossibile senza stoffa | Si compra ciò che si trova, il livello segue |
| Acquisti solo nella provincia | Anche dal mercato in terre amiche, oltre la riserva civile |
| Nel grano il rapporto contava solo gli eserciti già in carenza | Contati tutti (`all_asked`, `all_given`) |

Nessun prezzo e nessun tasso di consumo è stato modificato.

### Scorte

Medie per corsa, 20 anni, `new`. Merci in tonnellate, stoffa nell'unità del catalogo.

| Bene | Chiesto | Ottenuto | Soddisfatto | Mesi-esercito in carenza | Province in carenza |
|---|---:|---:|---:|---:|---:|
| Legna (E4.4: 46,6 %) | 7341 | 5168 | 70,4 % | 297 su 2996 | 10,3 |
| Stoffa (E4.4: 8,2 %) | 95,6 | 7,3 | 7,6 % | 1165 su 1311 | 44,2 |

- **Stoffa.** Vestiario di campagna quasi inesistente: la scorta mondiale passa da 187 a 37 unità, la popolazione
  consuma ciò che c'è e gli acquisti in mercato non trovano eccedenza. Il sistema registra la carenza e non crea stoffa:
  il freddo agisce di più (`provided`). Le spese per vestiario sono 7,3 d.c. in 20 anni, quasi nulle per questo.
- **Legna.** Il problema resta concentrato in poche regioni (Mongolia, Xinjiang, Gansu, Buriazia, Heilongjiang), con
  episodi che durano soprattutto 3–5 mesi, cioè l'inverno. La scorta mondiale cresce da 4795 a 42.736 t: esiste, ma altrove.
- **Grano.** Solo il 21,1 % del grano chiesto da tutti gli eserciti è requisito fisicamente. In terre con linee di
  rifornimento il rifornimento è 1000 per regola (`supply_of`), a prescindere dalle scorte: è la regola esistente
  dalla fase P1, non cambiata qui, e significa che **gli eserciti in patria non dipendono dalle scorte di grano.**
- **Provviste.** Comprate 5094 t per corsa: 4674 consumate, 388 ancora al seguito, 32 perdute con eserciti distrutti.
- **Foraggio e acqua** non sono scorte fisiche: sono solo denaro, e non vanno letti come merci immagazzinate.

Spese in 20 anni per categoria, d.c.: trasporti 841, preparazione 210, foraggio 195, acqua 152, alloggio 152, combustibile
85, vestiario 7.

### Preparazione preventiva, risultati

Per corsa di 20 anni: 41 preparazioni in pace, 37 di guerra contro il freddo, 0,5 contro il caldo, 104 acquisti di
provviste. Su 964 valutazioni di pace: 681 non convenienti, 143 senza scorte o in pausa, 97 troppo tardi, 1,6 fuori
bilancio. Delle preparazioni contro freddo e caldo, 78,2 hanno incontrato il rischio previsto almeno un giorno, 0,4 no.

Quasi tutte sono scorte di sola legna: la preparazione completa costa 0,7 d.c. per 1000 uomini, equivalenti a 70 uomini
al valore derivato dal reclutamento, e con il riparo in patria raramente si ripaga. **È una conseguenza dei valori
provvisori, non un risultato calibrato.**

### Simulazioni

10 seed (1444, 7, 99, 2, 3, 5, 11, 13, 17, 23), 20 anni; media e, tra parentesi, deviazione standard tra seed.

| Misura | E4.3 | E4.4 | E4.4.1 |
|---|---:|---:|---:|
| Eserciti congedati | 22,4 (4,7) | 22,2 (6,2) | 0,4 (0,7) |
| Eserciti attivi, media | 87,5 (1,6) | 87,3 (1,0) | 89,8 (0,7) |
| Uomini in armi, media | 209.442 (3849) | 208.699 (4230) | 231.167 (3558) |
| Reclutati | 245.990 (26.732) | 221.517 (29.338) | 155.936 (6444) |
| Paga, d.c./mese | 123 | 123 | 134 |
| Campagna, d.c./mese | 0 | 6,5 | 6,9 |
| Reddito, d.c./mese | 852 | 851 | 846 |
| Prestiti, Stati in media | 0 | 0 | 0 |
| Bancarotte | 0 | 0 | 0 |
| Perdite in battaglia | 77.716 (15.318) | 69.472 (12.675) | 73.678 (12.781) |
| Perdite per fame | 127.116 (19.473) | 119.680 (22.920) | 109.599 (18.422) |
| Perdite climatiche | 11.690 (980) | 8620 (1412) | 6582 (2228) |
| Province occupate | 320 (52) | 301 (59) | 292 (49) |
| Assedi vinti | 7,6 (4,0) | 6,9 (3,0) | 8,5 (2,9) |
| Guerre iniziate | 29,2 (3,2) | 28,4 (3,3) | 30,0 (2,6) |
| Ingressi nei quartieri | 0 | 288 | 78 |
| Preparazioni in pace | 0 | 0 | 41 |

Contro E4.3 per seed appaiati: fame −17.517 (8 seed in calo su 10), clima −5108 (9 su 10), province occupate −28,5
(7 su 10), uomini +21.725 (10 su 10), reddito −6,4 d.c./mese (10 su 10, −0,7 %).

50 anni, 3 seed, E4.3 → E4.4.1: eserciti congedati 46,7 → 0; uomini in media 238.251 → 263.797; paga 141 → 154;
campagna 0 → 7,5; reddito 908 → 906; fame 304.852 → 297.546; clima 29.007 → 15.759; assedi vinti 16 → 30; prestiti e
bancarotte 0. 599 mesi, 0 violazioni. Tre seed bastano a escludere un collasso, non a stimare gli effetti.

### Classificazione dei parametri

- **Storicamente supportati:** nessuno.
- **Derivati dai dati:** prezzi di grano, legna e stoffa e razione da `goods.json`; valore di un uomo dal costo di reclutamento.
- **Scelte di gioco:** quartieri, capienza, effetti della preparazione, peso legna/stoffa, pesi e limiti dell'IA.
- **Provvisori:** consumi di legna, stoffa, foraggio e acqua, quota dei trasporti, costo della preparazione.

**Nessun tasso di consumo è calibrato.**

### Problemi residui

- La stoffa è di fatto indisponibile: il catalogo non la produce nelle quantità che campagne e popolazione chiederebbero.
- Gli eserciti in patria hanno il grano per regola, senza consumare davvero le scorte.
- Foraggio e acqua non pagati non hanno conseguenze proprie. La sete e la perdita dei cavalli non sono simulate.
- Senza il congedo post-bellico gli Stati non smobilitano mai volontariamente: restano con l'esercito di guerra finché il
  saldo lo regge. +10 % di uomini, sostenibile nei conti, da valutare come scelta di gioco.
- Le province occupate calano in 7 seed su 10: causa non isolata.
- La scorta di legna della preparazione si somma al combustibile del mese: è protezione in più, non un anticipo.
- Una preparazione ordinata dal giocatore a metà mese scrive `foraged` fuori dalla finestra del controllo dei beni: il
  monitor delle invarianti, usato solo da riga di comando senza giocatore, non copre questo caso.
- Il rapporto militare deduce i congedi per esclusione: fa fede il registro.
- Righe e pulsanti dell'interfaccia non sono stati provati nel gioco grafico; la scorta di sola legna non ha un pulsante
  per il giocatore.
