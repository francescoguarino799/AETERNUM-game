# AETERNUM — Battaglie e assedi: gameplay e rappresentazione (31 ottobre 2026)

Fase richiesta come «P1.2.9 — Sistema di battaglie e assedi». La sigla P1.2.9 era già stata usata per la valutazione delle battaglie in campo aperto (`MILITARY_FIELD_BATTLES.md`): qui la fase è chiamata «battaglie e assedi», e i dati sono in `artifacts/military-battles-sieges/`.

- **Convenzioni:**
  - «osservato» = misurato nelle simulazioni o nei test;
  - «dedotto» = ricavato dal codice o dalle regole;
  - «non verificato a vista» = scritto e compilato, ma il gioco grafico non è stato avviato (vincolo della fase).
- **Catalogo degli asset e delle librerie:** [OPEN_SOURCE_MILITARY_ASSETS.md](OPEN_SOURCE_MILITARY_ASSETS.md).

## 1. Problemi iniziali

### 1.1 Battaglie (audit di `military.cpp`, `army_ui.cpp`, `miniature_ui.cpp`)

| Che cosa | Prima di questa fase |
|---|---|
| Dati della simulazione | `sim::Battle`: provincia, attaccante (chi arriva dopo) e difensore (chi teneva il campo), eserciti dei due lati, giorno d'inizio, giorni, perdite per lato. Morale e uomini stanno nei reggimenti degli eserciti. Il comandante contato è il più abile del lato (`best_skill`). |
| Mancava | gli **uomini portati sul campo** da ciascun lato: gli uomini all'inizio non si ricostruiscono quando un esercito si unisce a metà battaglia |
| Sulla mappa | una croce rossa a 34 pixel sopra il punto della provincia; un anello rosso sotto le formazioni in battaglia; la targhetta della forza in arancione |
| Disposizione | gli eserciti di una provincia in file di tre, **affiancati**, rivolti verso chi guarda: due eserciti nemici in battaglia sembravano due eserciti amici in sosta |
| Pannello | una riga nel pannello dell'esercito selezionato: «In battaglia contro X, giorno N; perdite P» |
| Animazioni | nessuna (modelli rigidi, nessuno scheletro) |
| Battaglie multiple | una croce ciascuna, nessun limite |

### 1.2 Assedi

| Che cosa | Prima di questa fase |
|---|---|
| Piazzeforti | solo le capitali (`fortified`); il gioco non ha livelli di fortezza né edifici |
| Guarnigione | sviluppo × 300 uomini; non cala mai durante l'assedio |
| Avanzamento | ogni giorno `min(uomini ÷ guarnigione, 2) × (0,5 + rifornimenti ÷ 2) ÷ 120`, nullo sotto la parità; sospeso durante una battaglia o con un nemico presente; perso se gli assedianti se ne vanno; chiuso dalla pace |
| Sulla mappa | una barra di 26 pixel sotto il punto della provincia, la stessa di un'occupazione aperta, nel colore dell'assediante |
| Fasi | nessuna: un numero da 0 a 1000 |

**Osservato** (simulazioni di P1.2.9, 100 anni):
- gli assedi presi durano in media 94 giorni (mediana 92–93, massimo 114 con seed 1444 e 161 con seed 7);
- a 10 e 50 anni: media 93–95, massimo 109–121;
- **tutte le durate stanno tra 2 e 5 mesi.**

**Due cause** (dedotte e misurate):
1. **La regola non lo permette.** Alla parità con rifornimenti pieni l'assedio dura 125 giorni (8 millesimi al giorno, arrotondati); senza rifornimenti al più circa 250. Con il doppio della guarnigione circa 63. Nessuna combinazione supera l'anno (test `AProlongedSiegeAndTheLimitOfThePresentRules`).
2. **Le capitali sono tutte uguali.** Lo sviluppo è 3 di base, +1 se costiera, +2 se capitale (`economy.json`), e nelle partite non cresce:
   - nel 1444 tutte le 201 capitali hanno sviluppo 5 o 6, e così ancora nel 1494 (salvataggio a 50 anni, seed 1444);
   - la guarnigione è quindi 1.500–1.800 uomini a Venezia come a Monaco;
   - l'IA porta il 120 % della guarnigione (P1.2.5), quindi il rapporto è quasi sempre 1,2–1,3, e la durata circa 95 giorni dappertutto.

## 2. Che cosa è stato fatto

### 2.1 Simulazione (minima, senza effetti sul risultato)
- **`Battle::attacker_engaged`, `defender_engaged`:**
  - gli uomini portati sul campo, fissati all'inizio e cresciuti con ogni esercito che si unisce, come arriva;
  - salvati, fuori dal checksum;
  - un salvataggio precedente li ricava dagli uomini presenti più le perdite;
  - il formato resta 19 (campi facoltativi).
- **`sim::siege_view`** e **`sim::SiegePhase`:** la lettura di un assedio in corso, per mappa, pannelli e test.
  - Fasi: accerchiamento, preparazione, logoramento della guarnigione, pressione sulle mura, breccia; più «fermo» e «sospeso».
  - Soglie in `military.json` → `sieges.phases`, controllate al caricamento.
  - Non è una regola: non cambia nulla.
- **Un solo calcolo degli assedianti:** `besiegers_of`, usato dalla regola e dalla lettura, così non possono divergere. Il comportamento è lo stesso: i checksum sono identici (§5).
- **Report militare:** distribuzione della durata delle battaglie (`battle_days`).
- **Non toccati:**
  - formule di combattimento, logoramento, rifornimenti, economia;
  - IA (P1.2.5, P1.2.8, P1.2.9);
  - liberazione delle capitali (P1.2.4);
  - pace e occupazioni.

### 2.2 Rendering
- **Modulo `game::war_scene`** (senza OpenGL, testato):
  - dati dei pannelli;
  - quali scene disegnare per intero;
  - schieramenti contrapposti;
  - pose di combattimento;
  - caduti;
  - scena dell'assedio;
  - tempi dei proiettili.
- **Segni** per ogni battaglia e ogni assedio, a ogni zoom, anche con le figure 2D (`war_ui.cpp`):
  - battaglia: spade incrociate, anello nei colori dei due lati, barra del morale; dopo la fine sfuma per 6 secondi nel colore del vincitore;
  - assedio: torre in un anello che si riempie con l'avanzamento.
- **Scene complete** (`miniature_ui.cpp`), al più 6 battaglie e 6 assedi in vista (prima quelli del giocatore):
  - battaglia: schieramenti che si fronteggiano, prima fila che colpisce, caduti in proporzione alle perdite, terreno cerchiato e polvere;
  - assedio: città, accampamento, trabucchi, torre d'assedio, mura con la breccia, proiettili, fumo, linea dell'accerchiamento.
- **Pannelli** della battaglia e dell'assedio con i dati della simulazione.
- **Shader delle miniature:** un attributo di posa per istanza (`i_pose`: inclinazione, caduta, sollevamento). Sempre una chiamata istanziata per parte di mesh.
- **Cinque modelli procedurali nuovi** (`aeternum_models`): città intatta, città con la breccia, padiglione, trabucco, torre d'assedio.

Dettagli in `docs/military.md` («Battaglie e assedi sulla mappa», «Fasi di un assedio») e `docs/miniatures.md`.

## 3. Proposta per assedi più profondi (NON applicata)

Il brief chiede di proporre prima le modifiche se le regole attuali non bastano. Non bastano (§1.2): nessun assedio può superare l'anno e tutte le capitali sono uguali. La proposta tocca solo il ritmo degli assedi, non le battaglie né il logoramento, ed è configurabile:

**A. Livello di fortificazione della capitale**, dallo sviluppo totale del regno che protegge (dataset 1444, osservato):

| Livello | Sviluppo del regno | Stati | Esempi |
|---|---|---:|---|
| 1 | sotto 15 | 120 | Monaco (6) |
| 2 | 15–39 | 47 | Napoli (38), Polonia (35), Mosca (32) |
| 3 | 40–99 | 21 | Venezia (56) |
| 4 | da 100 | 13 | Ottomani (349), Timuridi (220), Mamelucchi (199), Francia (127), Castiglia (112) |

Il dataset non documenta fortezze. Il regno è l'unico dato che distingue le capitali (lo sviluppo della provincia no). Soglie in `sieges.fortification.realm_development` = [15, 40, 100].

**B. Giorni alla parità per livello**, al posto dei 120 uguali per tutti: [100, 160, 240, 330]. Durata (dedotta dalla formula invariata) = giorni ÷ (rapporto, al più 2) ÷ (0,5 + rifornimenti ÷ 2):

| Livello | doppio della guarnigione, riforniti | 1,2× (margine dell'IA), riforniti | 1,2×, metà rifornimenti | alla parità, senza rifornimenti |
|---|---:|---:|---:|---:|
| 1 | 50 | 83 | 111 | 200 |
| 2 | 80 | 133 | 178 | 320 |
| 3 | 120 | 200 | 267 | 480 |
| 4 | 165 | 275 | 367 | 660 |

Una città piccola cade in 2–4 mesi; una grande capitale resiste da 6 mesi a quasi due anni.

**C. Logoramento della guarnigione** (facoltativo): con la città chiusa (assedianti almeno pari alla guarnigione), la guarnigione perde ogni mese una quota (per esempio 3 %) e l'assedio accelera di conseguenza; i soccorsi che rompono l'assedio la lasciano com'è. Serve un campo nuovo nel salvataggio (`garrison` corrente dell'occupazione).

**D. Guarnigione per livello** (facoltativo, da valutare con cautela): sviluppo × 300 più [0, 1.000, 2.500, 5.000]. Aumenta gli uomini che l'IA deve radunare (margine 1,2): le grandi capitali richiederebbero circa 8.000 uomini invece di 2.000.

**Rischi** (dedotti, da misurare dopo l'approvazione):
- assedi più lunghi in terra nemica significano più logoramento: l'IA potrebbe concludere meno assedi e stare ferma di più;
- le guerre potrebbero durare di più, o finire per pace prima della presa;
- la regola P1.2.5 dell'IA (margine sugli uomini) non guarda il tempo: potrebbe servire un criterio di durata accettabile.

Si misura con le stesse simulazioni di questa fase, confrontando A+B con A+B+C.

**Rappresentazione:** le fasi lette da `siege_view` si adattano da sole, perché seguono l'avanzamento. Con B un assedio lungo resta più a lungo in ogni fase, e accampamento e macchine restano sulla mappa per mesi.

## 4. Test (`tests/test_battles_sieges.cpp`, 17 test, tutti passati)

| # | Caso | Test |
|---|---|---|
| 1–4 | battaglia registrata, attaccante e difensore, perdite che crescono, morale che cala, presenti + caduti = impegnati | `ABattleIsRecordedWithItsSidesLossesAndMorale` |
| 5–6 | conclusione, vincitore nel registro e letto dalla mappa, ritirata (o distruzione) del perdente | `ABattleEndsWithAWinnerAndARetreat` |
| 7 | più eserciti, uno che si unisce dopo: contato come arriva | `BattlesWithSeveralArmies` |
| 8 | fasi in ordine; stima dei giorni giusta finché il ritmo non cambia, mai più veloce; un assedio veloce salta la preparazione | `ASiegeGoesThroughItsStretches` |
| 9 | assedio prolungato (parità contro doppio, rifornimenti) e limite delle regole attuali: sotto l'anno | `AProlongedSiegeAndTheLimitOfThePresentRules` |
| 10–11 | capitale fortificata (guarnigione dallo sviluppo) e provincia aperta senza assedio | `AFortifiedCapitalAndAnOrdinaryProvince` |
| 12–14 | interrotto da un soccorso (sospeso, avanzamento fermo), ripreso, tolto quando gli assedianti se ne vanno, chiuso dalla pace | `InterruptedLiftedAndEndedByPeace`, `TooFewBesiegersStall` |
| 15 | liberazione della propria capitale: nessun assedio (P1.2.4) | `FreeingOnesOwnCapitalIsNoSiege` |
| 16 | salvataggio e caricamento durante un assedio sospeso da una battaglia (mondo 1444): stessa vista, stessi uomini impegnati, stesso checksum, stesso seguito; salvataggio senza i campi nuovi | `SavedAndLoadedDuringASiegeAndABattle` |
| 17 | nessun assedio senza assedianti, giorno per giorno, con due soccorsi | `NoSiegeWithoutBesiegers` |
| 18 | indicatore di battaglia per ogni battaglia; schieramenti contrapposti | `EveryBattleHasItsIndicator` |
| 19 | indicatore e scena dell'assedio per fase e zoom; modelli dello scenario nel manifesto con licenza, leggibili | `EverySiegeHasItsIndicatorAndItsScene` |
| 20 | i pannelli mostrano i dati della simulazione (uomini, perdite, morale, comandante contato; guarnigione, assedianti, ritmo) | `ThePanelsShowTheSimulationsData` |
| 21 | il disegno non cambia la simulazione: stessa campagna con e senza tutti i calcoli di disegno ogni giorno, checksum uguali per 120 giorni; pose limitate e deterministiche | `DrawingNeverChangesTheSimulation` |
| 22 | molte battaglie: limite delle scene complete, prima il giocatore poi le più grandi, ordine stabile | `ManyBattlesAtOnce` |
| — | soglie delle fasi lette e controllate | `SiegePhasesAreConfiguredAndChecked` |

**Suite complete:** 730 su 730 sia nella build ci sia in release, eseguite a macchina scarica (`artifacts/military-battles-sieges/ctest_ci.log`, `ctest_release.log`). Una prima esecuzione ci, fatta mentre in parallelo compilava la release, aveva fallito `Policy.Performance`: è un test di tempi, e da solo e a macchina scarica passa.

**Test 18–22, limite:** verificano i dati da cui il disegno parte, non i pixel. Il codice OpenGL (`war_ui.cpp`, `miniature_ui.cpp`, lo shader) è compilato senza avvisi ma non è stato eseguito (§7).

## 5. Simulazioni (osservato)

`aeternum_sim run --check --report … --military-report …`, seed 1444 e 7, 10, 50 e 100 anni. Le esecuzioni di 100 anni sono state salvate e ricaricate a 50 anni (`artifacts/military-battles-sieges/run_all.sh`, sintesi in `summarize.js` → `summary.json`).

**Neutralità:**
- i checksum sono **identici a P1.2.9** su ogni orizzonte e seed:

  | | seed 1444 | seed 7 |
  |---|---|---|
  | 10 anni | `e7ceffda77b1c413` | `7b0297de20d3eac1` |
  | 50 anni | `ae3ffb6df6b87bff` | `ea3afc9f172b3b07` |
  | 100 anni | `911ec28ed4880c73` | `d92a36390e2f2aed` |

- 0 violazioni degli invarianti;
- i giri di salvataggio a 50 anni sono identici prima e dopo, e finiscono sugli stessi checksum;
- la fase non ha cambiato nessun risultato.

**Riferimento P1.2.8:** l'IA di P1.2.8 ricompilata con il report attuale riproduce il suo checksum a 10 anni (`69e9e9eaf9eece03`). Le differenze qui sotto vengono quindi **tutte da P1.2.9** (valutazione delle battaglie in campo aperto), non da questa fase.

| 100 anni | P1.2.8, seed 1444 | ora, seed 1444 | P1.2.8, seed 7 | ora, seed 7 |
|---|---:|---:|---:|---:|
| Battaglie concluse | 425 | 822 | 713 | 1.268 |
| Durata media / massima (giorni) | 1,7 / 7 | 1,6 / 6 | 1,7 / 7 | 1,6 / 7 |
| Perdite in battaglia / per logoramento | 99.813 / 746.642 | 288.096 / 597.473 | 173.509 / 1.105.773 | 388.881 / 744.633 |
| Assedi iniziati | 49 | 80 | 50 | 94 |
| … presi | 42 | 71 | 47 | 84 |
| … tolti | 2 | 1 | 1 | 1 |
| … chiusi dalla pace | 4 | 8 | 2 | 9 |
| Durata media / massima degli assedi presi (giorni) | 92,7 / 121 | 93,6 / 114 | 89,7 / 120 | 94,3 / 161 |
| Capitali conquistate | 42 | 71 | 47 | 84 |
| Province occupate | 1.111 | 1.031 | 1.820 | 1.492 |
| Assedi senza assedianti | 0 | 0 | 0 | 0 |
| Eserciti fermi in casa in guerra: giorni-esercito / sosta più lunga | 182.148 / 1.490 | 197.905 / 1.702 | 232.118 / 1.584 | 230.016 / 2.953 |

| 10 e 50 anni | P1.2.8, seed 1444 | ora, seed 1444 | P1.2.8, seed 7 | ora, seed 7 |
|---|---:|---:|---:|---:|
| Battaglie, 10 anni (durata media / massima) | 114 (1,9 / 7) | 140 (2,0 / 6) | 118 (1,9 / 6) | 240 (1,8 / 7) |
| Assedi presi, 10 anni (durata media / massima) | 5 (95,8 / 121) | 7 (94,4 / 109) | 3 (85,7 / 89) | 6 (95,3 / 110) |
| Battaglie, 50 anni (durata media / massima) | 277 (1,7 / 7) | 496 (1,7 / 6) | 387 (1,6 / 7) | 740 (1,7 / 7) |
| Assedi presi, 50 anni (durata media / massima) | 30 (94,4 / 121) | 34 (94,4 / 113) | 27 (91,8 / 120) | 33 (92,7 / 121) |
| Province occupate, 50 anni | 642 | 666 | 1.025 | 942 |

**Lettura:**
- **Le battaglie sono brevissime.** In 100 anni (seed 1444) la mediana è 1 giorno, il 90° percentile 3, il massimo 6; con seed 7: 1, 3 e 7.
  - Causa (dedotta dalla regola): ogni giorno un lato perde circa il 2 % degli uomini moltiplicato per il rapporto di forza, e il morale cala di 8 volte quella quota più il 3 % di fatica. Pari contro pari dura 5–6 giorni; 3 contro 1 due giorni.
  - L'IA di P1.2.9 cerca solo scontri favorevoli e molti eserciti arrivano con il morale non ancora recuperato: quasi tutte le battaglie si decidono in uno o due giorni.
  - Effetto sulla rappresentazione: la scena di una battaglia resta sulla mappa per uno o due giorni di gioco. Per questo dopo la fine il campo, i caduti e il segno restano 6 secondi, sfumando.
  - Allungarle è una modifica della regola di combattimento: non fatta, proposta al §8.
- **Gli assedi durano tutti circa tre mesi** (media 90–96, massimo 109–161), come al §1.2. La rappresentazione mostra le fasi, ma la loro durata resta quella delle regole attuali.
- **Nessun assedio senza assedianti** e nessuna incoerenza nelle occupazioni in nessuna esecuzione.

## 6. Prestazioni

**Non misurate a vista**: il gioco grafico non è stato avviato. Limiti dedotti dal codice:
- **Istanze 3D in più:**
  - per scena di battaglia, solo i caduti (al più `max_fallen` = 8) e le pose, che non aggiungono istanze;
  - per scena d'assedio, al più 1 città + 5 padiglioni + 2 trabucchi + 1 torre = 9;
  - con 6 + 6 scene complete al più circa 100 istanze, nelle stesse chiamate istanziate per categoria. Le strutture sono 456–1.470 triangoli vicine e 296–472 lontane;
  - **5 chiamate in più per parte di mesh** quando c'è almeno un assedio in vista (una per categoria di struttura).
- **Disegno 2D in più:**
  - per segno: circa 70 triangoli o segmenti;
  - effetti: al più 4 sbuffi per battaglia, 3 di fumo e 2 proiettili con la polvere per assedio, ciascuno di 10 triangoli.
- **CPU per fotogramma:**
  - `battle_views` (una volta, in `track_battles`);
  - `siege_view` per ogni assedio in corso, due volte (scene e segni): ciascuna scorre gli eserciti (qualche centinaio).
- **Attributo di posa:** l'istanza passa da 8 a 12 numeri a virgola mobile (32 → 48 byte).

## 7. Validazione grafica: che cosa resta da guardare

Il codice di disegno è compilato (ci e release, nessun avviso) ma **non è stato eseguito**. Nessuna resa è dichiarata verificata. Per osservarla:
1. **Modelli:** `aeternum` e poi F8 due volte: la seconda pagina della galleria mostra città, città con la breccia, padiglione, trabucco e torre d'assedio, con la stessa luce delle figure. Dallo script: `gallery scenery`.
2. **Assedio:**
   - scegliere uno Stato, dichiarare guerra a un vicino (scheda «Guerra», o `action war:<SIGLA>`);
   - mandare un esercito più grande della guarnigione sulla capitale nemica (`army select …`, `army route <provincia>`, `army confirm`; la guarnigione è nel suggerimento della provincia);
   - avvicinare la vista oltre 9 pixel per grado: la città, l'accampamento e la linea dell'accerchiamento, poi le macchine con l'avanzare delle fasi;
   - fare clic sul segno della torre per il pannello.
3. **Battaglia:**
   - portare un esercito su una provincia dove sta un esercito nemico, con il gioco in pausa o alla velocità più bassa: la battaglia dura in genere uno o due giorni;
   - osservare gli schieramenti contrapposti, la prima fila che colpisce, i caduti, il pannello (clic sulle spade);
   - dopo la fine, il campo che sfuma.
4. **Molte battaglie:** a zoom lontano più guerre in corso: soltanto i segni; avvicinandosi, al più 6 scene complete.
5. **Da giudicare sulle schermate:**
   - scala delle strutture (`structure_scale` 0,55) rispetto alle province;
   - leggibilità delle pose, colori degli anelli sopra la mappa politica;
   - sovrapposizione dei segni con i nomi delle province;
   - tempo per fotogramma con molte scene.

   Tutto è regolabile in `manifest.json` → `war_scenes` senza ricompilare.

## 8. Problemi aperti e funzionalità non completate

**Implementato:**
- dati della battaglia (uomini impegnati);
- lettura per fasi degli assedi;
- report della durata delle battaglie;
- segni e scene di battaglie e assedi;
- pannelli;
- pose;
- cinque modelli procedurali;
- galleria dello scenario;
- documentazione e catalogo;
- 17 test.

**Solo proposto:**
1. **Assedi più lunghi e diversi** (§3, A–D): livelli di fortificazione dal regno, giorni alla parità per livello, logoramento della guarnigione, guarnigione per livello. Da simulare e confrontare dopo l'approvazione.
2. **Battaglie più lunghe:** per esempio un morale che cala meno a ogni perdita (`morale_shock` sotto 8) o una durata minima. Cambia il bilanciamento delle battaglie: va deciso prima.
3. **Asset di terzi:** il *Castle Kit* di Kenney (CC0) per le macchine e le mura, dopo uno scaricamento manuale e una verifica a vista (`OPEN_SOURCE_MILITARY_ASSETS.md` §3).
4. **Animazione scheletrica** (ozz-animation con la *Universal Animation Library* di Quaternius): solo se il gioco avrà una vista ravvicinata delle battaglie, dove le figure superano le poche decine di pixel.
5. **Figura del comandante e arcieri:** il gioco non ha arcieri e il comandante non è una figura; aggiungerli è una decisione di gameplay.

**Problemi aperti:**
- resa grafica non osservata (§7);
- gli eserciti in battaglia sono disposti in due linee orizzontali fisse (chi arriva a sinistra). La simulazione non conserva la direzione da cui un esercito è arrivato, quindi lo schieramento non segue la geografia;
- lo stesso giorno di un assedio può iniziare e finire una battaglia: il segno «sospeso» compare solo se un fotogramma cade in quel giorno;
- nel report militare `battles.started` (66 a 10 anni con seed 1444) è minore di `battles.ended` (140). Probabilmente (dedotto, non verificato) il conteggio delle iniziate legge lo stato fra un giorno e l'altro e perde le battaglie iniziate e finite nello stesso giorno, che sarebbero circa la metà (durata mediana 1 giorno). Il numero delle concluse coincide invece con quello delle durate registrate (822 e 1.268 a 100 anni), quindi nel rapporto si usano le concluse. È solo diagnostica; va controllato e corretto.

