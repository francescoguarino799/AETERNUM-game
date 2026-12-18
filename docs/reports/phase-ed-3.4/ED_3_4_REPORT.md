# ED-3.4 — Evoluzione dinamica dell'araldica

Rapporto della fase ED-3.4 (brief «AETERNUM — ED-3.4 — Evoluzione dinamica dell'araldica»), 4 dicembre 2026.
**Stato proposto: completata con riserve, in attesa di revisione del proprietario del progetto.** ED-3.5 non è iniziata.

Legenda usata in tutto il rapporto: **Completato** · **Completato con riserve** · **Parziale** · **Non implementato**.

## 1. Audit iniziale

Prima di scrivere codice è stato letto quanto esisteva.

- **Registro araldico** `data/heraldry/heraldry.json`: 304 record, 329 simboli, tutti con file presente su disco.
  Il gioco risolveva il simbolo di uno Stato **per id d'entità**, attraverso `heraldry::primary_symbol`, e lo
  memorizzava in `state_symbols_` (cache dei simboli) ed `emblem_textures_` (cache delle texture).
- **Stati nati in partita (ED-3.3)**: `StateIdentity` aveva già i campi `symbol`, `emblem_kind` («provisional» o
  «restored») ed `emblem_note`, ma l'applicazione non li leggeva. Gli Stati `N###` mostravano sempre l'insegna
  provvisoria di colore pieno, anche quelli restaurati.
- **Casate**: nessuna arma nei dati, salvo i simboli con ruolo dinastico presenti nel registro.
- **Eventi politici strutturati** (fase 3.1, ED-3.2, ED-3.3): tutto ciò che serve è già registrato in
  `GameState::political_events`, cioè successioni (con le casate prima e dopo), estinzioni, regimi, governi,
  fondazioni, restaurazioni, dissoluzioni, assorbimenti, unificazioni, insurrezioni e autonomie.
- **Checksum**: il registro degli avvisi (`log`) entra in `Simulation::checksum`.

Matrice diagnostica:

| Aspetto | Prima di ED-3.4 |
|---|---|
| Identità separata dalla sigla | assente: il simbolo era legato all'entità |
| Versioni e cronologia | assenti |
| Provenienza mostrata | solo i campi del registro, nella scheda «Simbolo» |
| Stati dinamici | insegna provvisoria sempre, anche se restaurati |
| Casate | nessuna arma |
| Cambi di regime | nessun effetto sui simboli |
| Bandiere distinte | solo se il registro ha una bandiera |
| Generazione originale in partita | assente |

## 2. Inventario degli asset

Il registro di provenienza e licenze (`data/heraldry/provenance_register.json` e `.md`) è generato da
`scripts/heraldry/provenance_register.js`, che legge il registro senza modificarlo.

| Voce | Numero |
|---|---|
| Simboli nel registro | 329 (304 record) |
| File mancanti | 0 |
| Storici (immagine d'epoca), periodo documentato | 0 |
| Storici, periodo incerto | 6 |
| Ricostruzioni documentate | 58 |
| Ricostruzioni con periodo incerto | 104 |
| Originali AETERNUM (disegnati dalle regole del progetto) | 158 |
| Generati con Figma AI | 3 |
| Licenza documentata (licenza e pagina d'origine registrate) | 158 |
| Licenza da verificare | 171 |

**Nessun asset è stato cancellato, sostituito o modificato.** I 328 simboli originari (oggi 329) restano intatti.

## 3. Architettura introdotta

C'è **un solo sistema d'identità**: gli Stati restano quelli di `world::Campaign::nations` con la loro
`StateIdentity`. L'identità araldica (`GameState::heraldry`, tipo `HeraldryState`) è un registro accanto a essi, con
un proprio id permanente.

| Parte | File | Ruolo |
|---|---|---|
| Catalogo controllato | `data/heraldry/catalog.json` | smalti, forme, partizioni, pezze, figure, ornamenti, regole |
| Composizione (puro) | `src/heraldry/composition.{hpp,cpp}` | validazione, somiglianza, generazione deterministica, disegno, varianti, bandiera, blasone |
| Regole | `data/rules/heraldry.json` | cosa fa un cambio di regime, come si fonda l'identità di uno Stato nuovo, ornamenti, soglie |
| Evoluzione | `src/sim/heraldry_evolution.{hpp,cpp}` | legge gli eventi politici e produce versioni; sistema giornaliero «heraldry» |
| Persistenza | `src/sim/save.cpp` (formato 31) | identità, versioni, casate, periodi di regno, simboli dei movimenti |
| Interfaccia | `src/game/emblems.cpp`, `src/app/ui_components.cpp` | sezioni della scheda «Simbolo», strisce d'immagini, simbolo in testata e sulla mappa |
| Registro licenze | `scripts/heraldry/provenance_register.js` | classi di provenienza e di licenza |

**Modifiche a `src/sim/`, con la loro motivazione:**

- `simulation.hpp`: nuove strutture dati dentro `GameState` (necessario per salvarle).
- `heraldry_evolution.*`: nuovo sistema.
- `engine.*`: caricamento delle regole, installazione dopo «states» e aggiunta del nome all'elenco canonico.
- `save.*`: formato 31.
- `journal.cpp`: due nuovi tipi di avviso.
- `simulation.cpp`: gli avvisi «heraldry_*» sono **esclusi dal checksum**. Senza questa esclusione, accendere
  l'araldica avrebbe cambiato il checksum di ogni partita, pur non decidendo nulla.

**Nessuna regola di simulazione è stata toccata.** L'araldica non modifica proprietà, governi, casate, relazioni,
eserciti o denaro. Il test R01 lo verifica: 400 giorni con e senza araldica danno lo stesso checksum.

## 4. Sistema di identità araldica — **Completato**

- `HeraldicIdentity`:
  - `id` permanente, mai riusato (contatore `next_identity`);
  - gli Stati che l'hanno portata (`states`);
  - la tradizione (scudo, vessillo, sigillo, insegna rotonda);
  - le versioni, dalla più antica.
- `HeraldicVersion`:
  - id `H<n>`, data d'adozione e, se chiusa, di fine;
  - provenienza;
  - **un asset del registro oppure una composizione**, mai entrambi;
  - origine della bandiera e ornamento;
  - tipo di cambiamento, causa, evento politico d'origine;
  - regime, casata e governo dell'epoca;
  - versioni precedente e successiva, versione ripristinata, derivazione, causa di fine.
- Una versione **non viene mai riscritta**: un cambiamento chiude la precedente e ne apre una nuova. La dissoluzione
  e l'assorbimento chiudono l'identità, non la cancellano.
- La sigla dello Stato non cambia mai per un cambio di emblema (test I02/I03). Uno Stato restaurato con un nuovo tag
  `N###` continua l'identità del vecchio Stato (test S20).

## 5. Provenienza — **Completato**

Le categorie sono quelle del brief:

| Categoria | Valore interno | Etichetta mostrata |
|---|---|---|
| storico documentato | `historical` | storico documentato (immagine di un documento d'epoca) |
| ricostruzione | `reconstruction` | ricostruzione storica (disegno moderno da fonti) |
| originale AETERNUM | `original` | originale AETERNUM (non storico) |
| provvisorio | `provisional` | provvisorio |
| derivato | `derived` | derivato da un predecessore (originale AETERNUM) |
| ripristinato | `restored` | ripristinato da una versione precedente |

- La provenienza di uno Stato dello scenario viene dal `design_type` del suo simbolo primario.
- Le composizioni del gioco sono sempre «originale», «derivato» o «provvisorio»: **mai storiche** (test P06–P08).
  La didascalia in testata dice «non storico · composto dal catalogo del gioco».
- **Riserva**: i 6 simboli `historical` hanno tutti `historical_status` = PERIODO_INCERTO. Nell'interfaccia appaiono
  come «storico documentato», ma la loro datazione al 1444 non è verificata. L'etichetta andrebbe sfumata in una fase
  successiva; il registro lo dichiara già.

## 6. Licenze — **Completato con riserve**

- `heraldry::licence_ok` rifiuta «Opera del progetto». Il test P09 verifica che nessun disegno del progetto sia
  dichiarato libero.
- 171 asset su 329 hanno la licenza **da verificare**:
  - 158 originali AETERNUM con licenza «Opera del progetto». Il proprietario non ha ancora deciso la licenza, e
    l'autore materiale è un assistente AI, quindi la tutela d'autore non è certa in ogni ordinamento.
  - 3 output di **Figma AI** (`austria_interna`, `norvegia`, `slesia`): i termini non danno garanzie di non
    violazione.
  - 8 «Attribution» generiche senza licenza nominata (`trento`, `liegi`, `utrecht`, `salisburgo`, `treviri`,
    `colonia`, `magonza`, `varmia`).
  - 2 ricostruzioni disegnate dal progetto (`san_marino`, `vallese`).
- **Problema di provenienza emerso dall'audit**: i 3 output di Figma AI hanno nel registro `design_type`
  «historical_reconstruction». Nel gioco appaiono quindi come «ricostruzione storica», ma sono **immagini generate**.
  Il registro di provenienza li classifica come «generated». Non è stato modificato `heraldry.json`, perché il brief
  vieta di alterare i dati esistenti senza revisione: la correzione va decisa dal proprietario.
- Il catalogo di ED-3.4 è opera originale del progetto, con licenza da decidere dal proprietario. Questo è scritto in
  `catalog.json` e nella scheda di ogni composizione.

## 7. Composizione — **Completato con riserve**

Il catalogo (`data/heraldry/catalog.json`) contiene:

- **Smalti** (8): oro, argento, rosso, azzurro, verde, nero, porpora, arancio.
- **Forme**: scudo 5:6, vessillo 2:3, sigillo e insegna rotonda 1:1.
- **Partizioni**: pieno, partito, troncato, trinciato, inquartato.
- **Pezze**: fascia, palo, banda, scaglione, capo, bordura. Croce e croce di Sant'Andrea sono religiose e mai
  introdotte dal generatore.
- **Figure**: stella, stella a otto raggi, bisante, anelletto, losanga, plinto, torre. Corona (monarchica),
  crescente e croce scorciata (religiose) non sono mai introdotte dal generatore.
- **Elencate ma non disegnabili**: leone, aquila, aquila bicipite, elmo. Non vengono mai usate: disegnarle bene
  richiede un lavoro grafico che questa fase non ha fatto.
- **Ornamenti esterni**: corona, corona civica, spade.

**Regole di composizione:**

- al massimo 3 elementi;
- elementi incompatibili rifiutati (per esempio una fascia su un campo troncato, oppure tre torri);
- un sigillo usa un solo inchiostro;
- un elemento con restrizione si conserva solo se ereditato da un predecessore (test C26).

**Generazione deterministica** (`heraldry::generate`):

- È un'estrazione splitmix64 da un seme FNV-1a, composto da Stato, seme della campagna, scopo e tentativo.
- Prova fino a 48 candidati, poi ricade su una forma minima dichiarata (`fallback`).
- I modi sono: originale, derivato, rivendicato, movimento, unione, dinastico.
- Ogni candidato deve passare la validazione **e** restare leggibile a 20 px.
- Sopra il generatore, `compose()` controlla la somiglianza con ogni identità attiva: al massimo 0,85 in generale e
  0,70 con predecessori e successori fratelli. Prova 24 semi e tiene il meno somigliante.

**Riserva**: il controllo di somiglianza confronta solo le composizioni attive. Non può confrontare una composizione
nuova con le **immagini** del registro, perché la simulazione non decodifica immagini. È un limite documentato: una
composizione originale potrebbe somigliare per caso a uno stemma storico disegnato.

## 8. Regole cromatiche — **Completato**

- **Regola dello smalto** europea (metallo su colore, colore su metallo): applicata **solo alla forma «scudo»**. Non
  la si impone a tradizioni che non la conoscono.
- **Per tutte le forme**, contrasto di luminanza WCAG:
  - figura e campo almeno 2,0;
  - pezza e campo almeno 1,6;
  - le due parti di una partizione almeno 1,25.
- **Leggibilità piccola**: la quota di pixel della figura che si distinguono dal campo, misurata a 20 px, deve essere
  almeno 0,05 (circa 17 pixel contrastati).
  - **Taratura**: il valore iniziale 0,18 non era tarato. Su 120 composizioni generate, 13 restavano sotto, tra 0,06
    e 0,16: figure piccole ma ben contrastate, come tre losanghe d'oro in campo azzurro.
  - Fissata la soglia a 0,05, il caso peggiore rimasto (tre stelle d'argento su un vessillo, 0,043) era davvero poco
    leggibile. Per questo il **generatore scarta ora i candidati sotto soglia**, invece di abbassarla ancora.
  - **Riserva**: la metrica misura l'area contrastata, non la forma; una figura grande ma confusa passerebbe.
- Il colore dello Stato sulla mappa viene ricondotto allo smalto più vicino.

## 9. Evoluzione dinastica — **Completato con riserve**

- **Successione con una casa nuova**: chiude il periodo di regno precedente e ne apre uno nuovo, che può essere
  contestato se la corte è in crisi o in mano a un usurpatore. Assegna alla casa le sue armi: quelle del registro
  quando esistono, altrimenti una composizione «dinastica» originale.
- **Stemma nazionale**: cambia solo se porta lo **scudetto della casa**, cioè una composizione originale di una
  monarchia. In quel caso cambia solo lo scudetto: la provenienza e la derivazione restano quelle dello stemma
  nazionale (test D11; screenshot 05 e 06).
- **Simbolo storico del registro**: con un cambio di casa non cambia (test D12). La casa nuova compare nella sezione
  «Casate e loro armi».
- **Estinzione**: la casa resta nell'archivio, con la data di estinzione (test D13).
- **Casa restaurata**: segnata come tale (`restored`).
- **Riserva**: i nomi delle casate generate dal sistema dinastico sono spesso assenti. L'interfaccia mostra «casa
  senza nome nei dati (dyn_CAS)», cioè l'identificativo grezzo. È un limite dei dati dinastici esistenti, non di
  ED-3.4.

## 10. Evoluzione istituzionale — **Completato**

Le regole sono in `data/rules/heraldry.json`; vince la prima che corrisponde.

| Cambio | Azione |
|---|---|
| verso governo provvisorio | nessuna |
| nella stessa famiglia (es. monarchia feudale → assoluta) | nessuna |
| verso repubblica rivoluzionaria | **nuovo emblema** (derivato, se c'era una composizione; altrimenti originale). Il simbolo storico resta nell'archivio. |
| verso governo militare | variante istituzionale (ornamento: spade) |
| da monarchia a repubblica | variante istituzionale (la corona diventa una corona civica) |
| ritorno alla monarchia | **ripristino** dell'ultima versione portata sotto la monarchia, altrimenti una variante |
| altro | variante istituzionale |

- Un cambio di governo ordinario non cambia nulla (test D14/D16).
- Monarchia → rivoluzione → restaurazione produce 3 versioni, tutte conservate; la terza riprende lo stesso asset
  storico della prima (test D15/D20; screenshot 08 e 08b).

## 11. Stati dinamici — **Completato**

Il metodo dipende dall'origine registrata da ED-3.3:

- **Indipendenza o guerra civile**: il **simbolo del movimento**, che un movimento riceve all'insurrezione o
  all'autonomia, diventa emblema nazionale (test R02).
- **Secessione, frammentazione, successione**: identità **derivata**. Se il predecessore ha una composizione, se ne
  prendono gli smalti con una figura o una struttura propria. Se ha un'immagine storica, che non si può scomporre, se
  ne prende solo il colore, e la causa lo dice (test S17).
- **Uno Stato senza capo e con governo provvisorio** riceve un'**insegna provvisoria**. Diventa definitiva quando il
  governo provvisorio finisce, o dopo 12 mesi; la versione provvisoria resta nella cronologia (test I05; screenshot
  04).
- **Stati nati prima di ED-3.4**, cioè salvataggi in formato 30: ricostruiti da `emblem_kind` di ED-3.3, quindi
  provvisori o ripristinati.

## 12. Unificazioni — **Completato**

- **Composizione**: campo partito, con il primo smalto di ciascun predecessore e la figura del primo. Se i due smalti
  non si distinguono, si usa un metallo. **Mai tutti gli elementi di entrambi**: il test S23 controlla al massimo 3
  elementi e che la composizione sia valida.
- **Predecessori con immagini storiche**: nuova identità originale con i colori di entrambi.
- **Le identità dei predecessori** vengono chiuse, non cancellate.
- **Correzione fatta durante i test**: con due predecessori di smalti scuri (porpora e verde), la partizione non
  passava il contrasto e il generatore ricadeva sulla forma minima. Ora sceglie lo smalto leggibile.

## 13. Restaurazioni — **Completato**

- Lo Stato restaurato, anche con un nuovo tag `N###`, riprende **l'identità del vecchio Stato e la sua ultima
  versione**, con provenienza «ripristinato» e riferimento alla versione ripresa (test S20).
- L'ornamento è quello del regime attuale.
- Screenshot 07: Ferrara, annessa da Venezia, dissolta e restaurata come N003, mostra di nuovo lo stemma estense del
  registro.

## 14. Stati successori — **Completato**

- **Frammentazione**: i successori derivano dal predecessore. Il test S18 controlla smalti in comune, somiglianza
  inferiore a 1 e la provenienza «deriva da …».
- **Successore senza capo**: è provvisorio e poi riceve la sua identità derivata.
- **Annessione**: non cancella l'identità dell'annesso (test S22), che si chiude solo con la dissoluzione.

## 15. Cronologia — **Completato**

- `heraldic_history`: le versioni dell'identità, comprese quelle portate da un tag precedente.
- `dynastic_history`: le casate che hanno regnato.
- Nella scheda, la sezione «Cronologia araldica» mostra per ogni versione codice, data, cambiamento, provenienza,
  causa e fine, con la miniatura (screenshot 06c e 08b).

## 16. UI — **Completato con riserve**

La scheda «Simbolo» del pannello nazionale contiene:

- **Identità araldica**: emblema e bandiera affiancati, poi identificativo, tradizione, versione attuale, provenienza,
  data d'adozione, regime (con il nome leggibile), casata, bandiera e colori.
- Il **simbolo** del registro, con fonte e licenza, oppure la **composizione** (blasone, metodo, catalogo, licenza),
  oppure l'**insegna provvisoria**.
- **Varianti**: principale, ridotta, monocromatica, cerimoniale, militare, diplomatica (sigillo).
- **Cronologia araldica**, **Casate e loro armi**, **Simboli dei movimenti**.

Avvisi:

- l'adozione di un'identità (fondazione, rivoluzione, restaurazione) è un avviso del mondo;
- la variante istituzionale e il cambio dinastico sono avvisi per lo Stato del giocatore;
- un cambio di governo non produce avvisi (test U34).

Difetti trovati con gli screenshot e corretti:

- il regime appariva come identificativo grezzo;
- l'identificativo «AI-22» si poteva leggere come «intelligenza artificiale»: ora è «identità araldica n. 22»;
- la provenienza «provvisorio» appariva come «non documentato»;
- le didascalie lunghe delle varianti si sovrapponevano;
- un cambio dinastico diceva «deriva da» lo Stato stesso;
- Ferrara restaurata portava la corona sotto un governo provvisorio;
- la notifica di restaurazione diceva «Ferrara riprende lo stemma di Ferrara».

**Riserve:**

- la testata del pannello mostra ancora «regno · monarchia» dopo la rivoluzione castigliana: è il governo dello
  scenario, non dell'araldica;
- l'insegna provvisoria non ha un'immagine nella sezione «Identità araldica», solo in testata.

## 17. Renderer della mappa — **Completato**

- Ad ogni fotogramma `sync_heraldry()` confronta `HeraldryState::revision`. Quando cambia, rigenera i simboli
  (`refresh_state_symbols`) e invalida la scheda: mappa, testate ed elenchi mostrano il simbolo della versione
  attuale.
- Le immagini delle composizioni sono texture con chiave `heraldry:comp:<variante>:<ornamento>:<chiave>`. Si
  disegnano una volta sola e restano nella cache delle texture già esistente.
- Screenshot 08: dopo la rivoluzione, la mappa mostra sulla Castiglia il nuovo emblema.
- Un asset mancante, una chiave invalida o una variante ignota danno un errore leggibile e nessun crash (test U38).

## 18. Salvataggi — **Completato**

- **Formato 31**: la sezione `heraldry` contiene identità, versioni, mappa tag → identità, casate, periodi di regno e
  simboli dei movimenti. Le date sono numeri seriali.
- **Migrazione 30 → 31**: un salvataggio di formato 30 non ha la sezione. Al caricamento le identità si ricostruiscono
  dal registro e dai campi di ED-3.3, e il checksum resta uguale (test U37).
- **Difetto trovato e corretto**: la lettura della mappa tag → identità iterava `.items()` su un oggetto JSON
  temporaneo già distrutto (comportamento indefinito). Gli Stati nati in partita perdevano l'identità al caricamento
  (test P10, ora verde).
- **I salvataggi del giocatore non sono stati toccati**: le prove usano cartelle temporanee.

## 19. Test

`tests/test_heraldry_evolution.cpp`: 28 test sui 38 scenari del brief, più regressioni. I test aggiornati sono
`test_simulation_lab.cpp` (33 sistemi canonici, «heraldry» nell'ordine reale d'installazione).

| Gruppo | Test | Scenari |
|---|---|---|
| Identità | I01, I02_I03, I04, I05 | 1–5 |
| Provenienza | P06_P07_P08, P09, P10_I36 | 6–10, 36 |
| Casate e regimi | D11, D12_D13, D14_D16, D15_D20 | 11–16, 20 |
| Stati nati in partita | S17_S19, S18_S21, S20, S22_S24, S23 | 17–24 |
| Composizione | C25, C26, C27_C28, C29_C30, C30b | 25–30 |
| Interfaccia e persistenza | U31_U32_U33_U35, U34, U37, U38 | 31–35, 37, 38 |
| Regressioni | R01 (checksum uguale con e senza araldica), R02 (simbolo del movimento → emblema) | — |

**Risultati**, con CI e poi Release eseguiti in sequenza e mai in parallelo:

| Suite | Passati | Falliti | Saltati |
|---|---|---|---|
| CI | 1613 | 0 | 5 |
| Release | 1613 | 0 | 5 |

I 5 test saltati sono i 4 benchmark, che girano solo con la loro variabile d'ambiente, e il test GRIB, che richiede un
file ERA5. Il benchmark HeraldryBench, eseguito a parte in Release, passa.

Difetti trovati dai test e corretti:

- **Dangling reference nel caricamento**: vedi la sezione 18.
- **Unione di smalti scuri illeggibile**: vedi la sezione 12.
- **Soglia di leggibilità non tarata**: vedi la sezione 8.
- **Ordine canonico dei sistemi**: «heraldry» si installa prima di «war_crown_fall».

## 20. Screenshot

Gli screenshot sono stati presi dal **gioco vero** (`aeternum.exe`, finestra nascosta, cartella di salvataggi
temporanea), con lo script `artifacts/phase-ed-3.4/sessione_araldica.txt` e il registro
`artifacts/phase-ed-3.4/sessione_araldica.log`. Gli eventi politici sono stati provocati con il nuovo comando di
script `heraldry show|regime|secede|restore|succession`. Il comando chiama le funzioni reali della simulazione
(`found_state`, `change_regime`, `dissolve_state`, `restore_state`, `record_political_event`), e il sistema
giornaliero dell'araldica ha reagito come in partita.

| File (`artifacts/phase-ed-3.4/screenshots/`) | Caso del brief |
|---|---|
| `01_monarchia_storica_castiglia.png` | monarchia storica (ricostruzione documentata, corona) |
| `02_repubblica_venezia.png` | repubblica |
| `03_originale_aeternum_provenza.png` | originale AETERNUM del registro |
| `04_insegna_provvisoria.png` | emblema provvisorio (N001, senza capo) |
| `05_stato_dinamico_con_casata.png` | Stato dinamico (N002, derivato, con scudetto della casa) |
| `06_casata_diversa.png`, `06b_…`, `06c_…` | Stato con casata diversa (lo scudetto cambia), varianti, cronologia e casate |
| `07_stato_restaurato_ferrara.png` | Stato restaurato (N003 riprende lo stemma estense) |
| `08_rivoluzione_castiglia.png`, `08b_…` | rivoluzione: nuovo emblema, anche sulla mappa; cronologia H22 → H305 |
| `09_registro_notifiche.png` | registro con gli avvisi |

**Non verificato a schermo:**

- un'unificazione;
- il simbolo di un movimento;
- la variante istituzionale da monarchia a repubblica (verificata solo dai test).

Nessuna partita è stata giocata a mano.

## 21. Benchmark

`tests/bench_heraldry.cpp`, eseguito in Release con `AETERNUM_ED34_BENCH`. I risultati sono in
`docs/reports/phase-ed-3.4/bench_ed34.json`, e si confronta il secondo giro.

| Misura | Valore |
|---|---|
| Generazione di una composizione (2000 casi) | 0,43 ms ciascuna, 0 ricadute sulla forma minima |
| Fondazione di uno Stato (fino a 24 semi × generazione) | ≤ circa 10 ms, una volta |
| Disegno a 128 px (supercampionamento 4×4) | 22,7 ms ciascuno |
| Disegno a 20 px | 0,85 ms |
| Bandiera a 64 px | 4,1 ms |
| Somiglianza tra due composizioni | 39 ns |
| Cronologia di uno Stato (`heraldic_history`) | 0,19 µs |
| Digest dell'intero registro | 0,34 ms |
| Campagna di 10 anni con araldica (secondo giro) | 28 068 ms |
| Campagna di 10 anni senza araldica (secondo giro) | 28 112 ms |
| Checksum con e senza araldica | **uguali** (entrambi i giri) |

- **Costo del sistema giornaliero**: non misurabile, perché la differenza tra i due giri sta nel rumore (±2%).
- **Disegno a 128 px**: è il costo più alto. Si paga una volta per chiave: la texture resta nella cache. Aprire la
  scheda «Simbolo» di uno Stato con una composizione la prima volta disegna 6 varianti, la bandiera e le miniature
  della cronologia, quindi può costare circa 150–200 ms in un solo fotogramma. **Riserva**: non è distribuito su più
  fotogrammi, a differenza della decodifica degli emblemi del registro.
- **Esito delle campagne**: in 10 anni di campagna ordinaria, **0 versioni adottate in partita** (300 iniziali,
  188 periodi di regno, nessun simbolo di movimento, nessuna coppia di identità oltre 0,85 di somiglianza).
  - Nel periodo non sono avvenuti cambi di regime che producano un effetto, né successioni con una casa nuova, né
    nascite di Stati (riserva di ED-3.2B).
  - L'evoluzione araldica è quindi provata dai test e dalle sessioni provocate, **non da partite spontanee**.
- **Memoria**: 300 identità e 300 versioni con stringhe brevi, ordine di grandezza 100 KB. Non misurata con i
  contatori del processo.

## 22. Problemi aperti

1. **Figma AI**: 3 simboli generati sono classificati nel registro come «ricostruzione storica». Serve una decisione
   del proprietario.
2. **Licenze da verificare**: 171 asset (sezione 6).
3. **«Storico documentato» con periodo incerto**: i 6 simboli storici hanno tutti un periodo incerto.
4. **Somiglianza solo tra composizioni**: nessun confronto con le immagini del registro.
5. **Leggibilità misurata come area**, non come forma.
6. **Figure animali** (leone, aquila) elencate ma non disegnate: le composizioni originali sono geometriche.
7. **Nomi delle casate** spesso assenti nei dati dinastici.
8. **Nelle campagne ordinarie del 1444 nessuno Stato nasce da solo** (riserva di ED-3.2B). Le identità derivate,
   provvisorie e restaurate sono quindi esercitate dai test e dagli screenshot provocati, non da partite spontanee.

## 23. Funzionalità parziali

- **Parziale**: confronto di somiglianza con gli asset storici (punto 4).
- **Parziale**: figure del catalogo (punto 6).
- **Parziale**: bandiere. Per una composizione la bandiera è derivata e distinta (3:2, a bande); per un simbolo del
  registro si mostra la bandiera documentata, se esiste, altrimenti «non documentato». Nessuna bandiera viene
  inventata per uno Stato storico.
- **Non implementato**: scelta manuale dell'emblema da parte del giocatore; varianti regionali dello stile; araldica
  di città e province.

## 24. Preparazione per ED-3.5

ED-3.5 non è iniziata. Quello che lascia ED-3.4:

- un'API di sola lettura (`current_heraldry`, `heraldic_history`, `dynastic_history`, `composition_of`) che altre fasi
  possono usare senza toccare la simulazione;
- un catalogo estendibile: per aggiungere una figura basta disegnarla e segnarla `drawable`;
- le decisioni aperte del proprietario (sezioni 6 e 22) da prendere prima di una distribuzione.
