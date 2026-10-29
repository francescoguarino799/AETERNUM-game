# Changelog

Formato basato su [Keep a Changelog](https://keepachangelog.com/it/1.1.0/);
il progetto segue il [Semantic Versioning](https://semver.org/lang/it/).

## [Unreleased]

### Cambiato — integrazione dell'economia, crisi e bilanciamento (fase commerciale 6)

- **Scala dei prezzi**: prezzi base delle merci e costi di trasporto ×20, perché un
  punto di sviluppo produca circa dieci volte ciò che lo Stato ne ricava; prima le
  tasse valevano il doppio della produzione. Ancora di progetto in
  `docs/economy_integration.md`.
- **Crisi** (`src/sim/crises.*`, `data/rules/crises.json`):
  - approvvigionamento, finanziaria, commerciale (solo con una causa), monetaria;
  - riconosciute dagli squilibri della simulazione, con causa, durata, misura e
    recupero;
  - nessuna penalità aggiunta e nessun sorteggio;
  - sezione «Crisi economiche» nella scheda Economia.
- **Ristrutturazione** dei prestiti: una volta, sul doppio del termine, per un
  debitore che ha commerciato nell'anno.
- **IA**: movente protezionistico dei dazi, sul disavanzo commerciale annuo con
  isteresi.
- **Correzioni**:
  - date «mai» confrontate come giorni prima del 1970: false insolvenze e false crisi;
  - riserva per le rate che bloccava i mercanti indebitati;
  - nessun parametro di soglia cambiato.
- **Salvataggi**: formato 15 (migrazione 14 → 15, con i prezzi salvati moltiplicati
  per 20).
- **Documentazione**: `docs/economy_integration.md` e piano di collaudo di lungo
  periodo (`docs/reports/economy/piano-collaudo-lungo-periodo.md`, non eseguito).
- **Test**: `tests/test_economy_integration.cpp`, 13 test. I test di migrazione delle
  fasi 3–5 ora emulano anche i prezzi della scala vecchia.

### Aggiunto — politica commerciale: dazi, concessioni, trattati (fase commerciale 5)

- **Dazi** d'importazione e d'esportazione per Stato e per merce (`src/sim/policy.*`,
  `data/rules/trade_policy.json`, `docs/trade_policy.md`):
  - li pagano i mercanti alla frontiera tra due Stati e li incassano gli Stati;
  - base: valore alla partenza per l'esportazione, valore d'arrivo per
    l'importazione;
  - lo scambio non avviene se il margine non li paga.
- **Concessioni** a compagnie e gilde: esclusiva su una merce nelle province del
  concedente in un mercato, esenzione dai suoi dazi, canone pagato una volta,
  scadenza e revoca.
- **Trattati commerciali** (`trade_exemption`, `tariff_reduction`): consenso
  per regola, durata, fine da parte di ciascuna parte, ritorno ai dazi ordinari.
- **Gerarchia unica**: guerra > blocco > embargo > concessione > dazi.
- **IA**: dazio di entrata a gennaio sotto i 6 mesi di tesoro, tolto sopra i 24;
  beni essenziali esenti; risposta ai trattati per regola.
- **Interfaccia**: scheda «Commercio» dello Stato, con dazi, entrate, merci,
  accordi e azioni.
- **Salvataggi**: formato 14 (migrazione 13 → 14).
- **Correzioni**:
  - un mercante con cassa minima non compra più lotti in perdita per
    arrotondamento (fase 4);
  - la quota che un attore non può prendere passa agli altri (fase 4);
  - la scadenza di un trattato dice il suo tipo (diplomazia).
- **Test**: `tests/test_policy.cpp`, 20 test. In `tests/test_merchants.cpp` la
  concorrenza usa province di sviluppo 100.

### Aggiunto — mercanti, compagnie, credito e contratti (fase commerciale 4)

- **Attori economici** (`src/sim/merchants.*`, `data/rules/merchants.json`,
  `docs/merchants.md`):
  - case mercantili, una per mercato, come aggregato;
  - gilde, che riuniscono quote di capitale delle case di uno Stato;
  - compagnie di Stato, con capitale trasferito dal tesoro.

  Il loro capitale è separato dal tesoro e ogni trasferimento ha una causale.
- **Commercio tra mercati eseguito dagli attori**:
  - stesse opportunità, percorsi, capacità ed embarghi della fase 3, condivisi in
    `trade_opportunities` e non duplicati;
  - l'attore compra al prezzo dell'esportatore, paga il trasporto e vende al
    prezzo dell'importatore, solo con la cassa che ha;
  - concorrenza in proporzione alla capacità di pagare.
- **Credito**:
  - prestiti tra parti nella valuta di chi presta;
  - interessi separati dal capitale, rate, arretrati, insolvenza dopo 3 mesi,
    esclusione dal credito;
  - mercato del credito tra attori dello stesso Stato.
- **Contratti di fornitura**:
  - origine, fornitore e prezzo fissati per regola alla firma;
  - consegne mensili con ritardi, inadempimento e annullamento da parte
    dell'acquirente.
- **IA degli Stati**: compagnie e contratti per i cereali, con le stesse azioni del
  giocatore.
- **Interfaccia**: sezione «Mercanti e finanza» nella scheda Economia e azioni
  (compagnia, prestito, contratto, annullamento).
- **Salvataggi**: formato 13 (migrazione 12 → 13).
- **Test**: `tests/test_merchants.cpp`, 19 test. In `tests/test_embargo.cpp` la
  verifica del formato è sostituita con quella dei trattati salvati.

### Aggiunto — embarghi commerciali (fase commerciale 3.1)

- **Azioni**:
  - proclamare e revocare un embargo dalla scheda «Diplomazia» dello Stato
    bersaglio;
  - la sezione «Embarghi commerciali» separa quelli imposti da quelli subiti;
  - messaggi espliciti per un embargo già in vigore, un bersaglio non valido o un
    embargo contro sé stessi.
- **Divieto**: nessuno scambio tra province dei due Stati, né dentro un mercato
  né tra mercati, per qualunque percorso. Ripartizione per accordi
  (`allocate_deals`) e risultati invariati senza embarghi.
- **Rappresentazione**: un `Treaty` di tipo `embargo`; nessun cambio di formato.
- **Rapporto con guerra e blocchi**: condizioni separate; un embargo non chiude e
  non riapre collegamenti.
- **Test**: `tests/test_embargo.cpp`, 10 test.

### Aggiunto — reti commerciali, trasporti e flussi tra mercati (fase commerciale 3)

- **Rete tra i mercati** (`src/sim/trade.*`, `data/rules/trade.json`,
  `docs/trade.md`):
  - collegamenti via terra dove le province hanno un confine;
  - collegamenti via mare tra coste sulla stessa zona navigata o su zone
    adiacenti; il mare aperto non è navigato.
  - Ogni collegamento ha id stabile, km, costo per tonnellata e capacità
    mensile, tutti parametri di progetto.
- **Percorsi**: Dijkstra deterministico, con spareggio sugli id, ricalcolato solo
  quando cambiano i collegamenti aperti.
- **Arbitraggio**:
  - le merci vanno da un'eccedenza a una carenza quando il prezzo, confrontato in
    d.c., paga il trasporto;
  - allocazione per margine per tonnellata, con capacità condivisa tra le merci;
  - nessuna merce o denaro creati.
- **Pagamenti**:
  - l'importatore paga prezzo e trasporto all'esportatore, convertiti con
    `convert`;
  - arrotondamento per eccesso: nessun lotto gratis, anche negli scambi interni
    della fase 2.
- **Guerra e blocchi**:
  - collegamenti chiusi tra nemici;
  - struttura dei blocchi navali (`naval_blockades`), senza flotte nel gioco.
- **Correzione della fase 2**: la carenza della popolazione si calcola a parte da
  quella degli eserciti. Prima un acquisto non riduceva la carenza della
  popolazione dove stava un esercito.
- **Correzione**: rimossa in `src/provinces/generate.hpp` la copia duplicata di
  due dichiarazioni (incidente della fase 2).
- **Interfaccia**:
  - collegamenti del mercato e motivo delle chiusure;
  - merci importate ed esportate nella scheda della provincia.
- **Salvataggi**: formato 12 (migrazione 11 → 12).
- **Test**: `tests/test_trade.cpp`, 18 test.

### Aggiunto — merci, produzione, domanda e mercati regionali (fase commerciale 2)

- **11 merci** in `data/rules/goods.json` (`src/sim/goods.*`, `docs/goods.md`):
  - cereali, bestiame, pesce, sale;
  - legname, ferro;
  - tessuti, utensili, armi;
  - spezie, seta.

  Ognuna ha id stabile, unità, prezzo base reale, regole di produzione, domanda
  e conservazione. Sono tutti parametri di progetto, dichiarati tali.
- **Province**:
  - produzione per merce, da sviluppo, costa, latitudine, riquadri geografici e
    occupazione;
  - domanda potenziale, consumo effettivo e domanda insoddisfatta;
  - requisizione da parte degli eserciti presenti;
  - scorte con deterioramento e limite di conservazione.
- **Sostituto della popolazione**: lo sviluppo, più gli uomini degli eserciti.
  I cereali mancati riducono fino al 30% tasse e produzione della provincia
  (`ProvinceEconomy::supply_permille`).
- **Mercati regionali** dalla mappa (cella di 20° × 15°, confini di terra e zone
  di mare comuni):
  - prezzi da offerta, domanda e scorte, smorzati e limitati;
  - scambi allocati per resto maggiore, indipendenti dall'ordine;
  - limite di spesa del 10% del tesoro al mese.
- **Pagamenti tra valute**:
  - prezzo nella valuta del mercato;
  - compratore e venditore convertono con `convert` nella propria valuta;
  - si regola solo il saldo netto di ogni Stato, senza creazione di denaro;
  - nuovo campo `trade_balance`; `pay()` è il pagamento generico.
- **`price_level` attivo**: segue il cambio con ritardo e cambia i prezzi
  nominali; convenzione nominale/reale documentata.
- **Rapporto oro/argento**: struttura `metal_ratios` pronta e vuota, perché non
  esiste una fonte verificabile per il 1444.
- **Interfaccia**:
  - scheda Economia, sezione «Merci di …» della provincia scelta: mercato,
    prodotti, domanda, consumo, scorte, prezzo nominale e reale, eccedenze e
    carenze;
  - «Commercio del mese» nel tesoro.
- **Salvataggi**: formato 11 (migrazione 10 → 11); checksum invariata per le
  partite senza merci.
- **Correzione**: le province della mappa ricavate dalle unità amministrative
  hanno `seed` vuoto. La geografia delle merci usa `label_point`.
- **Test**: `tests/test_goods.cpp`, 18 test.

### Aggiunto — valute nazionali (fase commerciale 1)

- **Una valuta per Stato** (`src/sim/currency.*`, `data/rules/currencies.json`,
  `docs/currency.md`).
  - Ogni valuta ha un id stabile `cur_<TAG>`, un emittente, nome, simbolo,
    standard, metallo, stato del dato e fonti.
  - Tre valute d'oro sono documentate: ducato veneziano, fiorino fiorentino e
    fiorino ungherese.
  - Quattro valute hanno un nome storico ma un valore convenzionale: akçe, lira
    tornese, lira sterlina, maravedí.
  - Gli altri Stati hanno una «moneta di conto» di ripiego, dichiarata come tale.
- **Tesori, prestiti e pagamenti nella valuta dello Stato.**
  - Le regole restano nel *ducato di conto* (3526 mg d'oro fino, come il ducato).
  - Le somme si convertono dove toccano un tesoro: chiusura del mese,
    interessi, prestiti, investimenti, reclutamento, comandanti, doni.
  - L'IA e le soglie leggono il tesoro in ducati di conto.
- **Cambi** in milionesimi di ducato di conto, con aritmetica intera saturata.
  - Il cambio iniziale viene dall'oro documentato, altrimenti è alla pari.
  - Ogni anno si muove con la credibilità dell'emittente: stabilità, debito,
    bancarotta, arretrati.
  - Valore nominale, cambio e potere d'acquisto (preparato) restano distinti.
  - `Amount` e `add` impediscono di sommare valute diverse.
- **Politica monetaria**: solo strutture preparate (`price_level`,
  `seigniorage`, standard e contenuto metallico).
- **Interfaccia**:
  - scheda Economia e HUD mostrano tesoro e debito nella valuta, con
    l'equivalente in ducati di conto e il cambio scritto con le due valute;
  - entrate e uscite restano in d.c.
- **Salvataggi**:
  - formato 10;
  - migrazione 9 → 10: le valute vengono costruite al caricamento e i valori
    convertiti una volta;
  - checksum invariata per le partite senza valute.
- **Test**: `tests/test_currency.cpp`, 11 test.

### Cambiato — politica interna consolidata, versione ridotta e modulare

Raccomandazione B dello studio di fattibilità «Società e Potere».

- **Gruppi sociali** senza popolazione, ricavati ogni anno dall'economia
  (`society` in `data/rules/politics.json`): nobiltà, mercanti, artigiani,
  clero, funzionari, uomini d'arme, comunità rurali.
  - Le quote si muovono con sviluppo, coste, guerre, eserciti, debito,
    accentramento, e spostano il potere delle fazioni (×0,5–2 rispetto
    all'inizio).
  - Sezione «Società» nella scheda.
- **Il perché**: il sostegno delle fazioni come somma di cause con nome
  (`support_reasons`), la stessa per la simulazione e per la scheda; la scheda
  dice perché le fazioni più ostili si oppongono.
- **Scheda riordinata**:
  - prima la crisi e le decisioni;
  - le grandi assemblee mostrate per fazione, con tutti i nomi passando sopra.
- **Diplomazia**: uno Stato in crisi grave appare più debole ai vicini (−15%,
  −25%, −40% in guerra civile) e non apre guerre (`ai.internal_politics` in
  `diplomacy.json`).
- **Memoria**: i personaggi politici generati morti da oltre 40 anni vengono
  dimenticati; famiglie e storia restano.
- **Correzioni** trovate dallo studio di 100 anni:
  - riforme e rovesciamenti che riportavano allo stesso regime diventano cambi di
    governo o di dinastia;
  - le fazioni ricevono famiglie nuove fino al numero del loro regime (prima le
    casate si esaurivano);
  - `aeternum_sim run` conta le famiglie dallo stato, non dal diario.
- **Studio**: `docs/reports/politics/studio-100-anni.md`.
- **Test**: 4 nuovi in `tests/test_politics.cpp`, e limiti sulle distribuzioni
  di 25 anni. ROADMAP aggiornato (fase 3: 49%).

### Aggiunto — politica interna: istituzioni, fazioni, famiglie, crisi e rivoluzioni

- **ElectoralSim** (Apache 2.0, commit `bb2db033`), analizzato e portato selettivamente in
  C++ in `src/sim/electoral.*`:
  - D'Hondt, Sainte-Laguë, Hare, Droop;
  - coalizioni minime e connesse, tensione, stabilità, formazione del governo;
  - probabilità di caduta, Laver-Shepsle, Condorcet.

  Nessuna dipendenza Python. Licenza e avviso in `third_party/electoralsim/`.
  Decisione in `docs/politics/ELECTORALSIM_INTEGRATION.md`.
- **Regimi** con istituzioni proprie (`data/rules/politics.json`), 13 in tutto:
  - monarchia feudale (consiglio e, dove esistevano, ceti convocati);
  - monarchia assoluta e monarchia costituzionale (parlamento eletto, gabinetto
    di coalizione);
  - repubblica oligarchica (consiglio maggiore delle famiglie, Signoria eletta,
    popolo escluso);
  - Stato ecclesiastico e confederazione;
  - Impero (collegio degli elettori con i sovrani reali), sultanato, khanato,
    impero burocratico, shogunato, regno di lignaggi;
  - repubblica rivoluzionaria.
- **Persone e famiglie** persistenti e deterministiche:
  - nomi di 29 tradizioni regionali (`data/rules/political_names.json`), con
    patronimici, titoli onorifici, unicità tra i vivi;
  - nessun cognome di un sovrano documentato;
  - nascite, morti, matrimoni, rivalità, estinzioni, famiglie emergenti;
  - i personaggi generati sono sempre detti non storici; i sovrani documentati
    restano.
- **Fazioni**: potere, sostegno al governo e al regime distinti, obiettivo,
  organizzazione, mobilitazione, peso nell'esercito, memoria di concessioni,
  repressioni e rancori.
- **Tre livelli di crisi**:
  - perdita della maggioranza (negoziati, coalizioni, elezioni dove previste);
  - perdita del controllo (complotti, colpi di Stato, rivolte con mezzi
    limitati);
  - crisi rivoluzionaria (opposizione oltre l'80%, contraria al regime, coesa e
    organizzata).
- **Esiti** diversi: repressione, guerra civile, compromesso costituzionale,
  deposizione, rivoluzione con cambio di regime. Le sorti sono individuali e c'è
  un raffreddamento.
- **Effetti** su gettito, stabilità, riforme, reclutamento (guerra civile) e
  diserzioni reali.
- **Scheda «Politica»** del pannello:
  - nomi a ogni incarico, con tooltip;
  - selezione di persone e famiglie;
  - fazioni, crisi, rischi;
  - decisioni con le loro conseguenze.
- **Salvataggi** formato 9 (migrazione dall'8).
- `aeternum_sim run` riporta crisi, rivolte e regimi.
- **Test**: `tests/test_politics.cpp`, 24 test. Documento: `docs/politics/README.md`.

### Cambiato — governanti storici del 1444 come nomi, senza volti

- **Causa dei governanti fittizi**:
  - 188 delle 300 entità non avevano un capo documentato e il gioco generava
    un sovrano dai nomi casuali della sua tradizione (re cittadini, capi
    inventati di repubbliche e leghe);
  - per i 112 documentati la data di nascita era stimata a caso;
  - Georgia e K'iche' avevano dati errati.
- **Importazione ripetibile da Wikidata** (CC0):
  - `scripts/history/heads.js` con i Q-id;
  - `scripts/history/wikidata_rulers.js` scrive l'istantanea
    `data/history/1444/wikidata.json`, l'unico passo in rete;
  - `scripts/history/wikidata_merge.js` confronta offline date, religione,
    gruppo etnico e cariche, e segnala discordanze e conflitti;
  - rapporto in `data/history/1444/reports/rulers.md`.
- **Risultato**:
  - 170 entità su 300 con un governante storico (prima 112), di cui 55 con
    l'associazione confermata da una dichiarazione Wikidata;
  - 38 governi collegiali, 2 cariche vacanti, 4 capi contesi e 86 capi non
    identificati, senza nessun sovrano inventato;
  - Firenze: Cosimo de' Medici capo di fatto della repubblica, non re.
- **Interfaccia**:
  - nessun volto né riquadro per i ritratti;
  - sulla mappa il nome breve del governante sotto il nome dello Stato, quando
    c'è spazio, con un tooltip: nome completo, carica, età sulla data della
    partita (solo se la data di nascita la determina), religione, cultura,
    fonte;
  - pannello e scheda «Corte» a sole righe di testo.
- **Simulazione**: uno Stato senza governante identificato ha una corte senza
  sovrano (nessun erede, nessuna successione). L'identità documentata non entra
  nella simulazione né nel checksum.
- **Salvataggi** formato 8: identità di sovrani e personaggi; i salvataggi di
  formato 7 la riprendono dallo scenario.
- **Rimosso il sistema dei ritratti**, introdotto e tolto prima di una release:
  `assets/portraits`, `data/portraits`, `scripts/portraits`,
  `data/rules/portraits.json`, `src/game/portrait_painter.*`,
  `aeternum_portraits`, `docs/portraits.md`.
- Test: `tests/test_rulers.cpp`. Documento: `docs/rulers.md`.

### Aggiunto — prototipo di resa in Godot 4 (valutazione, il gioco non cambia)

- `prototype/godot4-render`: progetto Godot 4.7.2 separato.
  - Mappa d'Europa e del Mediterraneo in rilievo dalle quote ETOPO 2022 a 30″
    (NOAA), mare colorato dalla profondità.
  - Confini vettoriali a spessore costante; selezione delle province.
  - Miniature 3D degli eserciti del gioco con ombre e tre livelli di distanza.
  - Pannelli della corte (ritratto segnaposto) e della provincia; barra delle
    modalità.
  - Misura automatica `--bench` su Forward+, Mobile e Compatibility.
- `aeternum_export` (`src/export/main.cpp`): scrive i dati di una regione per il
  prototipo, dalla simulazione e dalla mappa del gioco.
- `docs/godot4-evaluation.md`: confronto, prestazioni misurate su Intel UHD 770,
  parti riusabili, stima dei costi, rischi, raccomandazione (migrazione graduale
  con un punto di decisione dopo la GDExtension della simulazione).

### Aggiunto — mappa strategica, modalità di mappa, eserciti più discreti

- Terreno dai raster Natural Earth 1:50m, pubblico dominio, verificati con
  SHA-256 in `data/geo/rasters.json`:
  - rilievo ombreggiato, colori del suolo nella mappa fisica, bacini oceanici;
  - lettore TIFF e riduzione in `src/geodata/raster.*`, comando
    `aeternum_import terrain`, passo «terrain images» delle build;
  - intensità per modalità (`render/terrain_style.hpp`): i colori degli Stati e
    dei dati non si mescolano mai al suolo;
  - fascia costiera e doppia linea di costa dichiarate come effetti grafici.
- Selettore delle mappe sul bordo destro: politica, economia, religione,
  evoluzione, fisica (tasti 7, 8, 9 nuovi; i pulsanti di modalità sotto la
  minimappa sono passati qui).
- Mappe tematiche dai dati reali (`src/game/thematic.*`,
  `data/rules/map_modes.json`):
  - economia: sviluppo ed entrate del mese;
  - religione: della corte del titolare;
  - evoluzione: occupazioni, liberazioni e sviluppo guadagnato.

  Ognuna ha legenda con i conteggi, note su ciò che manca, suggerimento e
  sezione nella scheda Provincia.
- Registro dei cambiamenti delle province nella simulazione
  (`GameState::province_history`) e grafico dell'evoluzione con tre intervalli;
  salvataggi formato 7 con migrazione dal 6.
- Eserciti:
  - miniature più piccole del 27–33 % e drappi all'80 %;
  - dissolvenza continua verso stendardi strategici, raggruppati per Stato con
    «×N»;
  - file sfalsate nella stessa provincia;
  - tacca proprio, alleato o nemico;
  - riquadro di clic di misura minima;
  - suggerimento con posizione e comandante.
- `docs/cartography.md`; 18 test (`tests/test_map_modes.cpp`).
- **Non verificato a occhio**: il gioco non è stato avviato in questa fase.

### Aggiunto — sovrani, dinastie, trattati ed eventi di corte

- Corti per i 300 Stati (`src/sim/dynasty.*`, `data/rules/dynasty.json`):
  - sovrano ed erede come personaggi con id, nascita, sesso, casata, tratti,
    ritratto, stato in vita;
  - i 112 capi di Stato documentati tengono nome e regno del dataset, con età
    stimata e detta tale;
  - gli altri personaggi sono generati da 45 tradizioni onomastiche per 95
    culture (`data/rules/names.json`) e indicati come non storici.
- Successione deterministica per legge (preferenza maschile, agnatica,
  elettiva), con crisi di successione ed elezioni; nascite e morti annuali dei
  personaggi generati; notifiche ed avvisi.
- 7 tratti con effetti moderati sull'IA diplomatica: guerra, alleanze, patti,
  pace, tradimento.
- Diplomazia:
  - patti di non aggressione con durata e scadenza, distinti dalle tregue;
  - matrimoni dinastici, denunce;
  - proposte dell'IA al giocatore (accetta, rifiuta, scadenza dopo 30 giorni);
  - cronologia della coppia con i motivi;
  - fine esplicita di alleanze, trattati e proposte di uno Stato eliminato.
- Eventi di corte in Lua 5.4.9 con sol2 3.3.0 (`src/sim/court_events.*`,
  `data/scripts/court.lua`): sandbox, limite di istruzioni, contesto in sola
  lettura, effetti limitati e applicati solo se lo script finisce senza errori.
- Pannello: sovrano ed erede con ritratto (segnaposto: **nessun ritratto è
  stato generato**), scheda «Corte» con la linea di successione, trattati,
  proposte e cronologia nella scheda Diplomazia.
- Salvataggi formato 6 con migrazione dal formato 5. 14 test
  (`tests/test_dynasty.cpp`). Documenti: `docs/dynasties.md`,
  `docs/scripting.md`.

### Aggiunto — miniature 3D degli eserciti

- Formazioni di figure tridimensionali al posto delle figure 2D:
  - alfiere con la bandiera dello Stato proprietario, fanti e cavalieri in
    proporzione ai reggimenti;
  - posizione lungo la tappa di marcia, rivolte verso la destinazione;
  - dimensione che cresce con lo zoom, due livelli di dettaglio;
  - anello di selezione, ombra, targhetta della forza;
  - ripiego 2D se i modelli non si caricano.
- Modelli GLB del progetto generati da `aeternum_models` (`src/game/miniatures.*`):
  fante, uomo d'arme a cavallo, alfiere, bombarda (non giocabile).
- Lettore glTF/GLB (cgltf 1.15, MIT) con manifesto per modelli esterni con
  licenza.
- Passaggio 3D istanziato (`src/render/miniature_renderer.*`) con profondità
  sopra la mappa 2D; buffer di profondità nella finestra e nelle schermate.
- Galleria (F8, script `gallery on|off`), script `armies 3d|2d`,
  `docs/miniatures.md`, 6 test (`tests/test_miniatures.cpp`).

### Aggiunto — diplomazia e IA diplomatica

- `src/sim/diplomacy.*` e `data/rules/diplomacy.json`:
  - opinione da relazioni, religione, cultura, confini e fatti della partita
    (che calano ogni mese);
  - alleanze con consenso e rottura, doni, dichiarazione di guerra con
    conseguenze (stabilità, opinione, alleati del bersaglio in difesa);
  - pace bianca accettata o rifiutata in base al punteggio di guerra e alla
    durata, tregue di 60 mesi.
- IA diplomatica mensile (ogni Stato un mese su tre): pace, alleanze, guerre,
  con le stesse azioni del giocatore; il mondo cambia senza il giocatore.
- Scheda Diplomazia (`src/game/diplomacy_card.*`) con opinioni, alleati,
  tregue e azioni; scheda Guerra con punteggio e durata.
- Salvataggi di formato 5 (tregue e opinioni), con migrazione dal 4.
- Riepilogo diplomatico in `aeternum_sim run`, `docs/diplomacy.md`, 11 test
  (`tests/test_diplomacy.cpp`).

### Modificato — diplomazia

- `can_declare_war` rifiuta durante una tregua.
- Nuova partita e caricamento installano gli stessi sistemi da una sola
  funzione (`Application::install_systems`).

### Aggiunto — redesign dell'interfaccia strategica

- La mappa occupa tutta la finestra. Barra superiore con marchio, simbolo
  dello Stato governato e indicatori reali (tesoro con saldo previsto,
  stabilità, debito, province con quelle occupate, uomini e addestramenti,
  guerre), con suggerimenti; data, pausa, cinque velocità, menu.
  Barra sinistra: Governo, Società, Economia, Guerra, Diplomazia del proprio
  Stato, Registro. Minimappa con la geografia vera, il rettangolo della vista
  (anche oltre la linea del cambio di data), clic e trascinamento, controlli
  delle mappe, della legenda e dei comandi (`src/game/hud.*`,
  `src/app/hud_ui.cpp`).
- Pannello della nazione nascosto all'avvio, che scorre da destra
  (`src/app/panel_ui.cpp`). Intestazione con simbolo e carta del territorio
  disegnata dalla mappa; schede Panoramica, Provincia, Governo, Società,
  Economia, Guerra, Diplomazia, Storia, Simbolo; pagina scorrevole; rapporti
  come stemmi cliccabili; secondo clic sullo stesso Stato: la scheda della
  provincia (titolare e controllo separati, occupazione in corso, eserciti,
  assedio non simulato).
- Un'unica tavolozza (`src/app/style.hpp`), icone disegnate dal codice,
  cornici dorate su registro, pannello dell'esercito e suggerimenti.
- Opzione «Animazioni dell'interfaccia». Tasto F1 per i comandi, legenda a
  comparsa. Comandi di script `click` e `wheel`.
- `docs/interface.md`, `ASSETS_LICENSES.md`, 7 test (`tests/test_hud.cpp`).

### Modificato — redesign dell'interfaccia strategica

- All'avvio e al caricamento la telecamera va sulla capitale, ma il pannello
  resta chiuso.
- Schede «Governo e società» → Governo e Società, «Rapporti» → Diplomazia,
  «Storia e fonti» → Storia.

### Rimosso — redesign dell'interfaccia strategica

- La vecchia barra superiore (`draw_top_bar`, `top_bar_click`) e la riga
  permanente dei comandi in basso, ora mostrata con F1.

### Aggiunto — schermata di selezione ed eserciti sulla mappa

- Schermata di selezione (`Scene::Start`, `src/game/start_screen.*`,
  `src/app/start_ui.cpp`, `data/rules/start_screen.json`): scenari, tutte le
  300 nazioni di `world_1444` con ricerca senza accenti, filtri per regione e
  territorio, mappa interattiva, scheda con soli dati dello scenario,
  consigliate con criterio dichiarato, nazione casuale riproducibile,
  salvataggi; le 41 nazioni senza territorio sono visibili ma non avviabili, con
  il motivo. Avvio con `start_campaign()` / `load_game()`.
  `docs/start-screen.md`, rapporto in `docs/reports/start-screen/`.
- Eserciti come miniature (`src/game/army_sprites.*`, figure di Toen CC BY 4.0
  in `assets/armies/`): una figura per tipo di reggimento presente, colore della
  nazione, insegna dal registro araldico, forza, segnalino compatto da lontano,
  suggerimento al passaggio del mouse.
- Province occupate tratteggiate nel colore di chi le controlla (fragment
  shader, solo dove `controller` ≠ proprietario), barra dell'occupazione in
  corso, legenda.
- Comandi di script `start ...`, `mouse X Y`, `mapmode`, `occupation on|off`.
- 12 test (`tests/test_start_screen.cpp`, `tests/test_armies_occupation.cpp`).

### Rimosso — schermata di selezione

- La pagina «Nuova Partita» del menu (`draw_page_new_game`): sostituita dalla
  schermata di selezione.

### Aggiunto — Fase 3.1 (completamento secondo la specifica dedicata)

- `sim::SimulationClock` (`src/sim/clock.*`) e `data/rules/time.json`: velocità
  configurabili, arretrato conservato tra i fotogrammi invece di scartato,
  blocchi del rendering oltre 0,25 s contati come pause brevi, data finale
  configurabile.
- Eventi programmati con id, priorità, chiave anti-duplicato, annullamento,
  stato e coda ordinata (`std::set`); `upcoming`.
- `Simulation::run` restituisce un `AdvanceReport` (giorni, mesi, anni, eventi,
  titolari o sovrani cambiati, fine campagna): il gioco aggiorna confini ed
  etichette quando cambiano i titolari.
- Calendario: confronto tra date, `days_between`, `CalendarKind`.
- Barra in alto: stato dell'orologio in parole; «campagna conclusa».
- Ritorno alla partita dal menu (Esc o F10), Esc dalla mappa apre il menu con
  nulla di aperto; comandi di script `pause`, `speed`; riepilogo con `--frames`.
- Formato di salvataggio 2 con migrazione dal formato 1.
- 13 test (`tests/test_sim_engine.cpp`) e 1 di migrazione.

### Rimosso — Fase 3.1

- `game::GameClock` (`src/game/calendar.*`): sostituito da `sim::SimulationClock`.

### Aggiunto — Fase 3.4: economia

- `src/sim/economy.*` e `data/rules/economy.json`: sviluppo delle province (base
  uguale, costa, capitale), entrate e uscite mensili voce per voce in millesimi
  di ducato, tasse, stabilità, prestiti forzati e bancarotta, investimenti, storico
  di 24 mesi, previsione; azioni con controlli `can_*` condivisi con
  l'interfaccia.
- Economia nel salvataggio e nel checksum.
- Scheda «Economia» nella scheda dello Stato con pulsanti reali per lo Stato
  governato; tesoro e bilancio nella barra; comando di script `action`.
- `src/sim/ai.*`: IA economica di base (rimborsi, tasse, investimenti) per gli
  Stati non governati dal giocatore.
- `aeternum_sim` installa economia e IA e stampa un riepilogo di bilanciamento.
- 8 test (`tests/test_economy.cpp`).

### Corretto — Fase 3.4

- Costo della corte proporzionale allo sviluppo: con un costo fisso 22 Stati di
  una provincia andavano in bancarotta a ripetizione (rilevato dalla
  simulazione dell'intera campagna).

### Aggiunto — Fase 3.1: motore della simulazione

- `src/sim/`: libreria `aeternum_sim` (date seriali, `Rng` xoshiro256** con
  flussi per sistema e giorno, `Simulation` con sistemi giornalieri, mensili e
  annuali in ordine fisso, eventi programmati, data finale, `checksum()`).
- `sim::GameState` possiede la campagna: `Application::campaign_` punta al suo
  strato politico; «Nuova partita» crea sempre una simulazione nuova.
- Prima regola sui dati: le 112 fine di regno documentate (solo anno) chiudono
  il regno il primo giorno dopo il periodo indicato, senza inventare il giorno;
  la scheda dice perché il trono è vacante.
- `aeternum_sim run` (simulazione accelerata), opzione `--seed`, comando di
  script `advance N`.
- 9 test (`tests/test_simulation.cpp`).

### Modificato — Fase 3.1

- `game::GameClock` non possiede più una data: trasforma il tempo reale in
  giorni da simulare; la data della barra viene dalla simulazione.

### Aggiunto — Fase 3.2: salvataggi

- `src/sim/save.*`: formato `aeternum-save/1` con metadati, scrittura atomica
  con copia `.bak`, elenco dei salvataggi, file danneggiati e formati futuri
  rifiutati con il motivo, verifica del checksum al caricamento.
- F5, salvataggio automatico nelle Opzioni, pagina «Carica Partita» reale,
  opzione `--saves`, comandi di script `save` e `load`.
- 5 test (`tests/test_save.cpp`).

### Aggiunto — Fase 2.9: schermata iniziale

- Menu principale come prima scena dello stesso ciclo (`Application::Scene`):
  logo con rosa dei venti, otto voci con icone disegnate, versione da
  `project(VERSION)` (header generato, nessuna copia a mano), link da
  `data/config/links.json` mostrati solo se configurati.
- `src/game/main_menu.*`: layout su griglia 1920×1080 scalato (testato a
  1920×1080, 1600×900, 1366×768 e altri formati), navigazione, animazioni a
  tempo reale, lettura di `THIRD_PARTY.md` per i crediti, elenco degli scenari.
- `src/app/menu_ui.cpp`: pagine Nuova partita (scenario e Stato, avvio con il
  loader esistente), Opzioni (schermo intero, finestra, vsync, livelli della
  mappa), Enciclopedia (Stati, fonti), Crediti; Carica partita, Multigiocatore
  e Mod dichiarano che i sistemi non esistono; conferma prima di uscire.
- Sfondo `assets/ui/main_menu/background.jpg`: ritaglio del panorama della
  reference (licenza da confermare, `background.json`, `THIRD_PARTY.md`).
- Renderer: `overlay_gradient`; l'atlante dei font passa a 2048 px quando i
  glifi non entrano (titolo a 96 px).
- Opzione `--skip-menu` (implicita con `--view`, `--select`, `--mode`, `--edit`,
  `--editor-script`), tasto F10, comandi di script `scene` e `menu`.
- 8 test (`tests/test_main_menu.cpp`).

### Corretto — Fase 2.9

- Gli screenshot salvano pixel opachi: la finestra ignora l'alfa del
  framebuffer, il BMP lo conservava.

### Aggiunto — Fase 2.8: sistema araldico

- `src/heraldry/`: registro araldico per id stabile (`data/heraldry/heraldry.json`)
  con tipo (stemma, bandiera, sigillo, insegna) e ruolo (Stato, casa regnante,
  sovrano, militare, capitale) distinti, stato di revisione, certezza, periodo,
  provenienza completa (voce, campo dell'infobox o ricerca, file di Commons,
  autore, licenza, sha1 d'origine) e sha256 del file; decodifica PNG/JPEG con
  stb_image; controlli automatici e CLI `aeternum_heraldry check [--report]`
  (nazioni mancanti, file assenti o illeggibili, associazioni errate, doppioni,
  provenienza e licenze, `verified` solo da una persona).
- `scripts/heraldry/`: raccolta dalle infobox delle voci già citate e ricerca su
  Wikimedia Commons, revisione con motivazione per ogni immagine
  (`review.js`), download delle miniature e `assets/heraldry/ATTRIBUTION.md`.
- Scheda dello Stato: simbolo nell'intestazione con le sue proporzioni, riga
  "che cos'è / candidato / certezza", scheda secondaria *Simbolo* con la provenienza;
  segnaposto neutro dichiaratamente provvisorio dove manca.
- Mappa politica: emblemi sopra i nomi degli Stati, solo da una certa
  dimensione del nome (20–40 px), nel posizionamento comune delle etichette;
  tasto C, opzione `--no-emblems`, comando di script `emblems on|off`.
- Renderer: texture RGBA con mipmap (`create_image_texture`, `overlay_image`),
  caricamento al primo uso con al massimo 4 decodifiche per fotogramma.
- Fonte `wikimedia_commons` nel registro delle fonti (in bozza).
- 12 test (`tests/test_heraldry.cpp`).
- Copertura al 1444: 110 nazioni su 300 con un simbolo candidato (97 dello
  Stato, 13 solo della casa regnante), 0 verificate da una persona, 190 con il
  segnaposto; 137 immagini, 235 immagini esaminate e scartate con il motivo
  (`data/heraldry/report.md`).

### Modificato — Fase 2.8

- Il test del controllo di rilascio conta 4 fonti in uso non approvate (si
  aggiunge Wikimedia Commons).

### Aggiunto — Fase 2.7: nomi degli Stati e nuova scheda della nazione

- `src/game/state_labels.*`: un'etichetta per Stato sulla parte più estesa
  (seconda solo per parti staccate grandi), ancorata dentro il territorio,
  dimensione continua con lo zoom (11–30 px), nomi lunghi su due righe, mai
  tagliati; ancore in cache, ricalcolate al cambio di titolare.
- Mappa politica: nomi degli Stati nel posizionamento comune delle etichette
  (niente sovrapposizioni, niente etichette sotto i pannelli), nomi dei
  continenti nascosti, nomi delle capitali che cedono il passo; legenda in basso
  a sinistra; opzione `--no-state-labels` per i confronti di prestazioni.
- Scheda della nazione riprogettata e più grande: intestazione con scudo nel
  colore politico, sovrano o capo politico in evidenza, dati chiave in colonne,
  schede secondarie solo con dati; struttura `head` / `facts` / `tabs` e
  `game::find_row`.
- 6 test (`tests/test_political.cpp`, `StateLabels*`), inclusa la verifica che
  ogni etichetta reale stia dentro il proprio Stato.

### Rimosso — Fase 2.7

- Pannello della provincia selezionata in basso a sinistra
  (`draw_selection_panel`), `MapQuery::describe`, `game::province_politics` e i
  loro test; le segnalazioni della diagnostica sono passate nel pannello F3.

### Aggiunto — Fase 2.6: confini politici dinamici e scheda dello Stato

- `src/game/political_map.*`: frontiere internazionali derivate dai titolari
  sui lati condivisi delle province, contorno e parti non contigue di uno
  Stato, cambio di titolare in memoria che riesamina solo i segmenti della
  provincia (risultato identico alla ricostruzione completa).
- `src/game/state_card.*`: selezione dello Stato dal clic e contenuto della
  scheda (sovrano o capo politico, erede solo se documentato, capitale e sede
  del potere, territorio, governo, religione, cultura, lingue, rapporti, storia
  e fonti), letto dalla campagna caricata; «Non documentato» / «Dato incerto»
  invece di valori inventati.
- Gioco: scheda con intestazione, colore come simbolo, pulsante di chiusura e
  tre schede; evidenziazione del territorio senza cambiare i colori; frontiere
  più marcate; i clic sulla scheda non arrivano alla mappa; Esc chiude;
  Maiusc+clic con F3 cambia il titolare (strumento di sviluppo, non salvato).
- Renderer: colore di una sola provincia aggiornato in place, evidenziazione
  del territorio. Script: `pick`, `expect-state`, `tab`, `close`, `owner`, `shot`.
- Dati: la campagna esporta il sovrano strutturato (`head`), lingue, varianti
  del nome, nota della capitale e date di esistenza; struttura per l'erede nel
  dataset (`heir`), senza dati nuovi.
- 11 test (`tests/test_political.cpp`: i 10 richiesti e l'integrazione sulla
  campagna reale); la scheda della Fase 2.5 è sostituita.

### Aggiunto — Fase 2.5: popolamento storico mondiale al 1º gennaio 1444

- Dataset `data/history/1444/` (generato da `scripts/history/*.js`, un modulo
  per macroregione): 304 entità politiche (300 presenti alla data, 3 fondate
  dopo e 1 cessata prima, escluse dalla campagna), 104 governanti, 101
  relazioni, 184 popoli senza Stato, 126 gruppi culturali, 30 religioni, 75
  lingue, censimento in 8 macroregioni e 45 sottoregioni, 18 lacune di ricerca,
  663 regole territoriali che attribuiscono tutte le 2 934 province terrestri
  (sovranità, controllo, autorità locale, pretese, popoli, confidenza, fonte).
  Tutto `draft` (25 entità `disputed`).
- Fonti: voce `wikipedia_en` nel registro (riferimento bibliografico, testo non
  copiato, licenza documentata); `scripts/check_history_sources.ps1` verifica
  ogni articolo citato con l'API MediaWiki (922 su 922: titolo, `pageid`,
  revisione) in `citations.json`.
- `src/history/` e CLI `aeternum_history` (`validate`, `build [--check]`,
  `coverage`, `titles`): modello, date parziali, validazione (id, riferimenti,
  date, esistenza alla data, entità future, province, capitali, fonti, stati),
  risoluzione delle regole con precedenza documentata, correzioni manuali in
  `overrides.json`, tag stabili, build deterministica della campagna
  `world_1444`, della sua provenienza (5 342 claim, alternative per le pretese)
  e dei rapporti di copertura globale e per macroregione, registro delle
  modifiche tra due build.
- Campagne: campi facoltativi per entità, capitale, signore superiore, sovrano,
  corte, controllo, autorità locale, pretese, attribuzione, popoli, fonti e
  relazioni; `world_1444` è la campagna predefinita del gioco.
- Gioco, mappa politica: colori dalla titolarità (schiariti se incerta,
  pergamena senza titolare), legenda, scheda dell'entità, segnaposto delle
  capitali, attribuzione nel pannello della provincia, regola e fonti nel
  pannello F3 (`--debug` per aprirlo all'avvio).
- 29 test (`tests/test_history.cpp`: i 20 controlli richiesti, 4 controlli
  aggiuntivi, 5 test di integrazione sui dati reali).

### Cambiato — Fase 2.5

- `aeternum_validate`: le campagne espongono anche `controller`,
  `local_authority`, `attribution`, `overlord` e `ruler` alla provenienza.
- I test del repository usano come "oggi" il 2026-10-26 (date dei nuovi dati).

### Aggiunto — Fase 2.4: zone marittime, stretti e collegamenti terra-mare

- Set `mari`: 144 zone marittime (`kind: "sea"`, attributi `sea`: categoria,
  poligoni d'origine, isolamento dichiarato) su tutta l'acqua di Natural Earth
  1:10m, divisa secondo i poligoni marini di Natural Earth (pubblico dominio);
  oceani, Mediterraneo, Mar Nero e altri mari grandi divisi per semi (convenzione
  di gioco documentata). `generation.method: "sea_zones"`, id da `set.json`,
  rigenerazione deterministica, zone modificate a mano conservate.
- Rete di navigazione (`navigation.json`, `aeternum-navigation/1`): 287
  collegamenti da bordi d'acqua comuni (mare aperto, passaggio stretto,
  stretto), contatti puntuali esclusi, percorsi (`route`), gruppi; 25 stretti
  con posizione (Natural Earth o a mano), larghezza misurata, rive; 1 157
  province costiere con le loro zone (coste, non porti).
- Validatore: controlli `sea.*` (sovrapposizioni, zone sulla terra, acqua
  senza zona, zone isolate o irraggiungibili, stretti, collegamenti verso zone
  inesistenti, grafo salvato contro le geometrie); comando `navigation`
  (`--write`, `--verify`, `--route`); `validate` controlla anche il mare.
- Gioco: strato `sea_zones` e record di zone, collegamenti e stretti in
  `world.aegeo` (formato 5, importatore 8); selezione delle zone, modalità 6
  Mari (rete, nomi secondo lo zoom, legenda), tasto K (stretti), coste delle
  province nel pannello.
- Correzioni: area sferica esatta per lati lunghi (`ring_area_km2` integrava
  sin(lat) solo ai vertici: migliaia di km² di errore sui tagli oceanici e area
  non nulla per schegge degeneri); differenze booleane sull'intero pianeta a
  tasselli (`clip_difference_tiled`).
- 21 test (`tests/test_seas.cpp`: i 20 casi richiesti e l'integrazione sui dati reali).

### Aggiunto — Fase 2.3: validazione topologica delle province mondiali

- `src/provinces/topology.*`: tutte le province di tutti i set controllate come
  una sola partizione della terra, senza gioco né OpenGL. Coppie da un indice
  *sort-and-sweep* sui riquadri (antimeridiano incluso). Controlli: geometrie
  duplicate, sovrapposizioni classificate (numeriche, reali, duplicati),
  confini non coincidenti e vertici quasi coincidenti, segmenti ripetuti,
  punte, frammenti lontani, parti che si toccano, ritorno della proiezione,
  lacune classificate (scheggia, isola, lago, terra, non classificata) con le
  province vicine.
- Grafo di adiacenza mondiale (`land_border`, `point_contact`, `proximity`,
  stretti e collegamenti dichiarati), anche fra set diversi; `graph --out` /
  `--check`; confronto con i vicini di `world.aegeo` (l'importatore ora usa lo
  stesso grafo: 25 confini fra set prima mancanti).
- Rapporti `validate.md`, `validate.json`, `diagnostics.geojson`,
  `adjacency.json` con categoria, posizione, valore misurato, causa probabile e
  suggerimento; ordinamento deterministico; `--region`, `--provinces`
  (incrementale); codici di uscita 0 / 3 (solo segnalazioni non bloccanti) / 1 / 2.
- `repair`: solo diagnosi per default; con `--apply` solo riparazioni sicure
  (duplicati, punte di larghezza nulla, orientamento, anelli senza area,
  chiusura), verificate (area, bordi condivisi, integrità), con copia di
  sicurezza, registro ed evento `repair`; province verificate protette.
- Gioco: mappa **5 Diagnostica** dal rapporto (sola lettura), segnalazioni
  della provincia selezionata; tasto **V** nell'editor per la validazione
  incrementale; controlli al caricamento di `world.aegeo` (id duplicati,
  coordinate non finite e vicino di sé stessi bloccano; vicini non reciproci e
  punti etichetta fuori posto sono avvisi).
- `docs/topology.md`; 27 test di topologia (i 22 casi richiesti, indice, regioni,
  incrementale, dati reali, mappa diagnostica), 2 test dei controlli al caricamento.

### Aggiunto — Fase 2.2 (seconda parte): mappa provinciale mondiale e stile da atlante

- Province su tutte le terre: set `mondo` (2 888 province) da Natural Earth
  admin-1 1:10m con regole documentate (paesi piccoli interi, paesi
  frammentati per regione amministrativa, unità minuscole unite alla vicina),
  isolotti e schegge di costa attaccati all'unità più vicina; 99,9999% della
  terra coperta, 0 geometrie non valide. `generation.method: "admin_units"`,
  id stabili legati all'elenco di unità, dismissione con successori.
- La regione pilota è ricostruita come unione di province e dipartimenti
  moderni assegnati alle 46 province storiche (sostituisce le celle di Voronoi);
  estensione = unione delle sue province.
- Cause dei confini errati documentate e corrette (`docs/world.md` §1):
  Voronoi, estensione a mano, punte di larghezza nulla dopo l'arrotondamento,
  anelli che toccano sé stessi.
- Validatore: adiacenze da bordi condivisi, autointersezioni con sweep line,
  copertura con operazioni globali, fori che toccano l'esterno in un punto
  ammessi (OGC), riepilogo delle lacune.
- `coverage-report` (copertura per continente e paese), estensioni
  `"provinces"` e `{"world_except": [...]}`.
- Stile da atlante: oceani petrolio, pergamena, tavolozza con vicini sempre
  diversi, confini fra gruppi più marcati, rilievi, reticolo, etichette con
  font IM FELL (OFL) e stb_truetype, barra con data e velocità (regole del
  prototipo), cornice, rosa dei venti; `.aegeo` formato 4 (etichette).
- 14 nuovi test (204 in totale).

### Aggiunto — Fase 2.2: editor geografico e confini su dati reali

- Editor dei confini nel gioco (tasto `E`, `--edit`, `--author`): sposta,
  aggiunge ed elimina vertici (anche dei vicini che condividono il confine),
  parti, nuove province, annulla/ripeti, aggancio ai vertici, sblocco esplicito
  delle province `verified`, pannello con stato, metodo, fonti e modifiche non
  salvate. Salvataggio con controlli minimi, copia di sicurezza in
  `backups/`, registrazione come `record-edits` e reimportazione della mappa.
  Libreria `aeternum_editor` (senza grafica, testata).
- Riferimenti ISTAT 2026 (regioni, province, comuni; CC BY 4.0) nel registro
  delle fonti; `scripts/fetch_istat` con SHA-256; lettore di shapefile e
  conversione UTM→WGS84 (serie di Krüger); `import-reference` scrive copie
  derivate senza toccare gli originali.
- `geometry_source`: `modern_reference` e `gameplay_approximation` (nuovo nome
  di `manual_drawing`, ancora letto). Una geometria moderna non può essere una
  ricostruzione storica.
- Comandi `backups`, `restore`, `compare-reference`; `--editor-script` per
  l'automazione; generazione `fill_around_protected` per l'editor.
- `docs/editor.md`; 14 nuovi test.

### Cambiato — Fase 2.2

- Aosta adotta il confine ISTAT della Valle d'Aosta come `modern_reference`
  (`draft`, non verificata storicamente); bozze vicine rigenerate.

### Aggiunto — Fase 2.1: modello dati delle province e id stabili

- Schema `aeternum-provinces/2`: varianti dei nomi (`names`), `kind`
  (`land`, `sea`, `lake`), `predecessors`, `created_at` / `modified_at`,
  `tool` nella storia, `dataset_version` nelle fonti, id dismessi (`retired`).
- Regole degli id e ciclo di vita: `rename`, `retire` (divisione, fusione,
  sostituzione, dismissione); un id dismesso non si riusa mai.
- Vista della provenienza (`show`) costruita dal registro e dai claim, senza
  copiare licenze; distinzione tra stato del confine, della fonte e dei claim.
- Migrazione `migrate` con copia di sicurezza; gli strumenti non riscrivono
  file in schema vecchio. `.aegeo` formato 3 (tipo e date per provincia).
- 14 nuovi test.

### Aggiunto — Fase 2: province, confini disegnati e validatore geografico

- Formato ufficiale versionato delle province: `data/world/provinces/<set>/`
  con `set.json` (schema `aeternum-province-set/2`: regioni, continente, semi,
  collegamenti marittimi, eccezioni documentate) e `provinces.geojson`
  (`aeternum-provinces/1`): id stabile, nome, geometria, regione, continente,
  `boundary_status`, `generation_method` (`automatic` / `manual` /
  `manual_corrected`), `geometry_source`, fonti, note e revisione con hash
  canonico SHA-256 della geometria e storia.
- Protezione delle geometrie approvate: una geometria `verified` modificata
  torna `needs_revision`; `check-verified` blocca in CI le modifiche non
  registrate. Solo una persona diversa dall'autore può verificare.
- Validatore geometrico (`aeternum_provinces validate`) con livelli errore,
  avviso, revisione umana ed eccezione documentata e tolleranze esplicite:
  integrità, anelli, autointersezioni, buchi, parti, antimeridiano, area,
  sovrapposizioni, lacune, terra fuori dalle province, mare, adiacenze
  (confine terrestre, contatto puntiforme, contatto in mare, stretto,
  collegamento navale), copertura per stato, coerenza con le fonti.
  Rapporti testo, JSON e annotazioni GitHub.
- Bozze automatiche (`generate`) che rigenerano solo le province automatiche
  in bozza, escludono l'area protetta e scrivono un rapporto; non toccano mai
  geometrie manuali o approvate.
- Flusso di disegno con QGIS: `extract`, `replace`, `record-edits`, `review`,
  `diff`, `export-reference`; script `scripts/provinces.ps1|.sh`.
- Modalità mappa `4` «Revisione confini» con legenda degli stati; il pannello
  della provincia mostra stato, metodo e sorgente della geometria.
- Libreria `aeternum_geodata` (manifest e terre 1:10m condivisi), nuovi
  test (162 in totale), `docs/provinces.md` riscritto, `docs/campaigns.md`.

### Cambiato

- La regione pilota `italia_pilota` è migrata al nuovo formato: 46 province,
  tutte `automatic` + `draft`, forma invariata. Non sono confini storici.
- File `.aegeo` formato 2 (stato, metodo e sorgente per provincia):
  va rigenerato.

### Aggiunto — Punto 1: fonti, licenze, provenienza e revisione

- Registro centrale delle fonti `data/sources/registry.json` (schema
  `aeternum-sources/1`): stati di licenza `verified_compatible`,
  `verified_incompatible`, `pending_review`, `unknown`; obblighi a tre valori
  più `unknown`; prove testuali dei termini; uso `in_use` / `candidate` / `excluded`.
- 7 fonti valutate: Natural Earth (in uso), Wikidata, OpenHistoricalMap,
  historical-basemaps, Seshat, World Historical Gazetteer (candidate),
  Euratlas (esclusa, licenza incompatibile). Nessuna approvata da una persona.
- Provenienza dei dati (`data/provenance/`, schema `aeternum-provenance/1`):
  dichiarazioni per soggetto e campo con fonti, citazioni, periodo di validità,
  confidenza, alternative e motivazione; tipi `attested`, `interpretation`,
  `estimate`, `design_choice`, `unknown`.
- Workflow di revisione `draft` → `in_review` → `verified` / `needs_revision` /
  `rejected` con storia tracciata; solo una persona può verificare.
- `aeternum_validate`: regole strutturali e di coerenza (bloccanti in CI),
  controllo di rilascio `--release` sui tag, attribuzioni `--credits`,
  annotazioni `--github`.
- Provenienza onesta dei dati esistenti: `demo_1444` e `italia_pilota` sono
  `development`, descritti come scelte di gioco non ricercate; 35 semi citano
  il punto esatto di Natural Earth, 11 sono manuali; la popolazione è `unknown`.
- `docs/data-sources-and-licensing.md`, modello di PR per dati storici, issue
  template aggiornato, 34 nuovi test.

### Cambiato

- `data/geo/sources.json` rimanda al registro (`"source"`); licenza e termini
  non sono più duplicati nel manifest. Il file `world.aegeo` va rigenerato
  (cambia l'impronta, non la geometria).

## [0.2.0] — Fase 2: motore proprio e pianeta reale

### Cambiato

- Il gioco passa da Godot a un **motore proprio in C++20** (SDL3 3.4.18,
  OpenGL 3.3 core, CMake). Il prototipo Godot è stato spostato, intatto e
  funzionante, in `prototype/godot/`.

### Aggiunto

- Dati geografici reali: 12 dataset Natural Earth 5.1.2 elencati in
  `data/geo/sources.json`, scaricati e verificati con l'hash git del tag
  (`scripts/fetch_natural_earth.ps1/.sh`).
- `aeternum_import`: lettura GeoJSON, validazione e riparazione delle geometrie
  (Clipper2), gestione di antimeridiano e anelli polari, triangolazione (earcut),
  rapporto dei problemi, file binario `.aegeo` versionato con impronta per la
  rigenerazione; ricerca di località (`places`).
- Livelli separati: geografia fisica (terre 1:10m/50m/110m, isole minori, laghi,
  fiumi, mari con nome), riferimento moderno (confini e paesi, solo consultazione),
  province di gioco, possedimenti (campagna).
- Province pilota `italia_pilota` (46) ricavate dalle coste reali: partizione per
  massa di terra, isole senza seme, adiacenze terrestri, continente.
- Campagna dimostrativa `demo_1444` (non verificata) con validazione.
- Renderer: buffer statici per livello, colori per elemento da texture palette,
  livelli di dettaglio, avvolgimento est-ovest, MSAA, evidenziazione di
  cursore e selezione, interfaccia di debug, screenshot fuori schermo.
- Applicazione: trascinamento, zoom verso il cursore, tastiera, modalità
  fisica/politica/province, confini moderni facoltativi, opzioni da riga di
  comando per automazione e misura delle prestazioni.
- 102 test GoogleTest, compresi test di integrazione sul pianeta importato.
- Toolchain portatile verificata per Windows, script di build, CI su Linux e Windows.

### Limiti noti

- Confini interni delle province generati (Voronoi), non storici; province solo in Italia.
- Tempo, economia e salvataggi non ancora portati nel motore C++.
- CI non ancora eseguita; GCC e MSVC non provati localmente.

## [0.1.0] — Milestone 1: prototipo eseguibile (Godot)

Mappa dimostrativa stilizzata, 13 Stati e 46 province, scelta della nazione,
tempo con pausa e 5 velocità, bilancio mensile a virgola fissa, salvataggio
rapido, 69 test. Dettagli in `prototype/godot/`.
