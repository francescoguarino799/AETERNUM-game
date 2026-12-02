# E4.5: guerra, assedi, terra bruciata, destino della Corona e smobilitazione

Codice: `src/sim/war_peace.*`, `war_city.*`, `war_crown.*`, `war_rules.*`, `war_state.hpp`, `war_save.*`,
`src/game/war_card.*`. Parametri: `data/rules/military.json`, sezione `war`. Test: `tests/test_war45.cpp`.
Tabelle complete: [20 anni, 10 seed](../reports/war/20-anni-10-seed.md), [50 anni, 3 seed](../reports/war/50-anni-3-seed.md).
Con `aeternum_sim run --without-war` si riproduce E4.4.1 (checksum identici su 10 seed a 20 anni).

## Cosa esisteva

| Sistema | Prima | E4.5 |
|---|---|---|
| Guerre | Relazione `war` tra coppie, senza motivo | Resta tale; `WarRecord` aggiunge obiettivo e andamento |
| Pace | Solo bianca; `owner` non cambiava mai in gioco | `make_peace` resta; il trattato vi aggiunge le clausole |
| Assedi | Solo capitali, nessun effetto ambientale | Stesso assedio, con ritmo e usura ambientali |
| Città | Nessun dato sugli insediamenti | Capitale documentata, o sviluppo sopra la soglia di `politics.json` |
| Corti | `Court`, `succeed`, legittimità | Riusati; nessun sistema di personaggi nuovo |
| Rifornimento | Pieno in ogni provincia controllata | In terra occupata conta ciò che c'è davvero |

## Guerra e pace

**Obiettivi.** Fissati alla dichiarazione, dal mondo com'è in quel momento: `reconquest` se il nemico possiede province cedute
dall'attaccante, `claim` se ne rivendica, `dynastic` con un matrimonio dinastico e un trono senza erede, `vassalize` con uno
Stato molto più piccolo, altrimenti `territory`. Gli alleati hanno `defend_ally`. Le guerre del dataset restano `unstated`: il motivo
non viene inventato. `liberate` e `independence` esistono nei trattati, ma nessuna dichiarazione le sceglie ancora.

**Punteggio.** -100..100, simmetrico: occupazioni, capitali, obiettivi, battaglie, perdite, forze residue (massimo 5 punti),
alleati, finanze, sovrani prigionieri. Più eserciti da soli non bastano a chiedere nulla: la soglia è 10.

**Clausole.** Cessione e restituzione di province, riparazioni, liberazione di Stati, indipendenza, vassallaggio, unione personale, riscatto,
liberazione di prigionieri, status quo. `validate_terms` rifiuta province doppie, Stati inesistenti, l'ultima provincia, province occupate da terzi.
La cessione di una capitale ne assegna un'altra. Le riparazioni pagano ciò che il tesoro ha, senza creare denaro.

**Negoziato dell'IA.** Dopo 12 mesi, ogni 3 mesi: chi è avanti chiede secondo l'obiettivo, chi è indietro accetta se regge il costo, altrimenti
controproposta. Chi sta per prendere la capitale nemica entro un anno non si ferma a trattare. Dopo 48 mesi lo status quo è accettabile.

## Smobilitazione

`weigh_establishment` stima l'organico di pace: minaccia del vicino più forte non legato (pesata sull'opinione), reddito, debiti, province
da presidiare. Sotto minaccia uno Stato può spendere fino al doppio. Dopo 3 mesi di pace scioglie il 20 % dell'eccesso al mese, i reggimenti più deboli
per primi. Il giocatore non viene mai ridotto. Il reclutamento risale se la minaccia cresce. **Non c'è manpower:** il dato `base_manpower` non è simulato.

## Assedi e ambiente

`siege_pace_permille`: durezza di E4.1 (terreno, stagione, altitudine), severità di freddo e caldo, fatica degli assedianti; mai sotto 0,4. Le perdite climatiche
degli assedianti restano quelle di E4.3, senza duplicazioni. La guarnigione non ha esposizione: consuma grano e legna veri ogni mese; senza grano
è carestia, senza legna nel freddo si logora di più. Un esercito di soccorso sospende l'assedio come prima. Nessuna malattia.

## Città e terra bruciata

| Livello | Tempo (giorni) | Scorte | Strutture | Sviluppo |
|---|---:|---:|---:|---:|
| 1 Evacuazione | 15 | 70 % trasferito nello stesso mercato | −5 % | 0 |
| 2 Sabotaggio | 30 | −40 % | −20 % | −5 % |
| 3 Terra bruciata | 30 | −80 % | −50 % | −25 % |
| 4 Devastazione totale | 45 | −95 % | −80 % | −60 % |

Tutti i valori sono provvisori. Il danno agisce su ciò che il modello ha davvero: scorte e `ProvinceEconomy::development`, da cui seguono produzione, reddito, guarnigione e capienza.
Si esegue alla prima chiusura del mese dopo il tempo necessario, solo se la provincia è ancora del proprietario e la guerra è in corso. Senza città il massimo è il livello 3.
La devastazione totale chiede una seconda conferma. L'IA agisce solo se perde di almeno 20 punti, con un invasore di almeno 3000 uomini non contrastato, entro il 10 % dello sviluppo del regno,
un ordine al mese. Non usa mai il livello 4 e nelle capitali solo l'evacuazione.

**Ricostruzione.** +0,5 % al mese da sola, +2,5 % con l'investimento, che costa denaro e legna reali. Dal livello 4 servono circa 13 anni senza investimento.

**Recupero in città.** In una città controllata, per la quota di uomini che trovano posto e la quota di città in piedi: fatica ×1,5, morale ×1,5, riparo come i quartieri (non si sommano), provviste
comprate dalle scorte reali, rinforzi se almeno metà della città è in piedi.

## Destino della Corona

La domanda si pone con un assedio della capitale oltre il 15 %. Restare rallenta l'assedio a 0,8 per 180 giorni e aumenta il recupero del morale nella capitale. Fuggire richiede un rifugio
controllato, senza nemici né assedi, raggiungibile da terre amiche entro 40 giorni; costa legittimità, stabilità, ritmo dell'assedio ×1,1 e coordinamento.

Alla caduta con il sovrano presente il destino si estrae **una sola volta** dal seed: fuga 45 % (meno 25 % con oltre un anno di blocco, meno 40 % senza rifugio), poi morte 15 % (30 % se presa d'assalto), altrimenti cattura.
La morte passa da `succeed`. In cattura governa l'erede adulto come reggente, altrimenti un consiglio: nessun personaggio inventato. Dopo 24 mesi con un reggente la corte proclama il successore.
Prigionia: 4 % di morte annua, riscatto in trattato o in pace. Uno Stato senza sovrano individuale non ha questa meccanica.

L'IA pesa probabilità di caduta, soccorsi, erede, legittimità e un temperamento derivato dal seed. Senza rifugio resta.

## Simulazioni

10 seed, 20 anni, E4.4.1 → E4.5. Stesse condizioni iniziali.

| Misura | E4.4.1 | E4.5 |
|---|---:|---:|
| Guerre iniziate | 30,0 | 31,8 |
| Durata mediana delle guerre, giorni | 1275 | 457 |
| Durata media, giorni | 986 | 748 |
| Eserciti in media | 89,8 | 93,1 |
| Uomini in armi, media | 231.167 | 222.241 |
| Reggimenti smobilitati | 0 | 79,7 |
| Paga, d.c./mese | 134 | 128 |
| Reddito, d.c./mese | 846 | 854 |
| Stati con prestiti, media | 0 | 0,05 |
| Bancarotte a fine corsa | 0 | 0 |
| Perdite in battaglia | 73.678 | 37.104 |
| Perdite per fame | 109.599 | 93.554 |
| Perdite climatiche | 6582 | 3392 |
| Province occupate | 292 | 189 |
| Assedi vinti | 8,5 | 7,8 |

Eventi per corsa: 44,3 trattati, 38,1 province cedute, 45,2 ordini di terra bruciata (29,2 / 1,2 / 6,3 eseguiti ai livelli 1 / 2 / 3, 4,9 superati dagli eventi), 3,2 città ancora ferite a fine corsa.
Corona: 4,1 fughe e 3,6 permanenze decise dall'IA; alla caduta 2,2 catture, 1,0 morti, 0,3 fughe.

50 anni, 3 seed: 599 mesi, 0 violazioni, 0 bancarotte, nessun prestito; reddito 906 → 918, uomini 263.797 → 238.166, assedi vinti 30 → 15,3, province cedute 46.

## Fonti storiche

Le fonti servono a capire che cosa modellare, non a fissare numeri. **Nessun tasso viene da esse e nessun parametro è calibrato.** Consultate solo come risultati di ricerca: da verificare su opere specialistiche.

| Tema | Che cosa sostiene | Fonti |
|---|---|---|
| Mosca 1812 | Le cause dell'incendio restano discusse | [Wikipedia](https://www.wikipedia.com/wiki/1812_Fire_of_Moscow), [Russia Beyond](https://www.gw2ru.com/history/3233-who-burned-down-moscow-1812). Opera da consultare: A. Mikaberidze, *The Burning of Moscow* (2014) |
| Palatinato 1689 | Devastazione per negare risorse al nemico | [German History in Documents and Images](https://germanhistorydocs.org/en/the-holy-roman-empire-1648-1815/broadside-depicting-the-destruction-of-heidelberg-1689-under-the-leadership-of-french-general-melac-undated-engraving), [Britannica](https://www.britannica.com/topic/history-of-Europe/War) |
| Giovanni II di Francia | Catturato a Poitiers nel 1356, riscatto trattato a Brétigny nel 1360 | [Ransom of John II](https://en.wikipedia.org/wiki/Ransom_of_John_II_of_France), [Britannica](https://www.britannica.com/EBchecked/topic/304699/John-II) |
| Assedi moderni | Il dibattito Parker-Parrott sulle fortificazioni | [Military Revolution](https://en.wikipedia.org/wiki/Military_Revolution), [Cambridge History of War](https://resolve.cambridge.org/core/books/cambridge-history-of-war/fortification-and-siege-warfare/8F764F36518A15B5358AC85F9E575154) (capitolo non letto) |

**Non trovate:** fonti su smobilitazione dopo grandi guerre, ricostruzione postbellica e rifornimento degli assedianti.

## Classificazione dei parametri

- **Storicamente supportati:** nessuno.
- **Derivati da altre regole del gioco:** tregua, esaurimento, soglia urbana, razione, combustibile, capienza per sviluppo.
- **Scelte di gioco:** pesi del punteggio, costi delle clausole, limiti dell'IA, fasce delle città, bonus della Corona.
- **Provvisori:** ritmo degli assedi, danni e costi della terra bruciata, ricostruzione, probabilità alla caduta, riscatti, riparazioni, smobilitazione.

## Problemi aperti

- **Guerre più brevi:** la durata mediana scende da 1275 a 457 giorni, con molte paci appena superati i 12 mesi. Le perdite in battaglia si dimezzano e le province occupate calano del 35 %. È l'effetto più forte di E4.5, ed è una scelta di bilanciamento ancora da valutare.
- **Assedi a 50 anni:** vinti 30 → 15,3 su 3 seed, mentre a 20 anni su 10 seed quasi non cambiano (8,5 → 7,8). Non spiegato.
- **Previsione d'assedio dell'IA:** `forecast_siege` non conosce ritmo ambientale né scorte della guarnigione: l'IA sottostima la durata in condizioni difficili.
- **Obiettivi non raggiunti da nessuna dichiarazione:** `liberate`, `independence`, successione distinta da `dynastic`. Gli Stati legati non possono dichiarare guerra al signore.
- **Prigionieri:** mancano scambio e abdicazione imposta per trattato.
- **Trattati del giocatore:** condizioni calcolate dal punteggio; nessuna scelta clausola per clausola. La controproposta è possibile solo come nuova richiesta.
- **Unione personale:** è una relazione; il trono non viene unito.
- **Evacuazione senza destinazione:** se nel mercato non c'è un'altra provincia amica, si paga e non si trasferisce nulla.
- **Bonus della Corona:** agisce su assedio e recupero del morale, non sulla battaglia in sé.
- **Città:** ricavate da capitale e sviluppo, in mancanza di dati sugli insediamenti.
- **Scenari storici:** tre scenari sintetici ispirati; non coprono campagne napoleoniche né assedi prolungati specifici.
- **Interfaccia:** verificata solo come logica della scheda; mai vista nel gioco grafico.
