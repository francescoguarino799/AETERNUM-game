# AETERNUM — Roadmap

Roadmap ufficiale in otto macro-fasi. Aggiornata il 27 ottobre 2026 (Macrofase 4, fase 4.4A; schermata di selezione,
eserciti sulla mappa, redesign dell'interfaccia, diplomazia e IA diplomatica,
miniature 3D, sovrani, dinastie e trattati, mappa strategica e modalità di mappa;
quest'ultima non è ancora stata vista nel gioco, quindi i punteggi della resa
grafica non salgono).
Versione del progetto: 0.2.0. Lo storico dettagliato del lavoro già fatto, con
la numerazione interna delle fasi (2.x, 3.x), è in [docs/roadmap.md](docs/roadmap.md).

## Come si leggono le percentuali

- Ogni macro-fase ha un elenco di funzionalità con un **peso** (totale 100).
- Punteggio: **1** completata e verificata (test o esecuzione reale);
  **0,5** implementata ma non verificata; **frazione misurata** se parziale
  (per esempio 205 capitali su 300); **0** assente o bloccata.
- Percentuale = Σ peso × punteggio. I pesi sono una scelta di progetto,
  dichiarata qui e modificabile; i punteggi vengono da verifiche reali.
- **Verificato da persone** è separato: nessun dato storico o geografico è
  stato ancora rivisto da una persona (solo `github:`/`person:` possono farlo).
- La Fase 1 usa i numeri di [FOUNDATION_AUDIT.md](FOUNDATION_AUDIT.md),
  aggiornati con le verifiche successive.

| # | Macro-fase | Stato | Completezza verificata |
|---|---|---|---:|
| 1 | Fondamenta e mondo | in corso | **74 %** |
| 2 | Campagna giocabile | in corso | **93 %** |
| 3 | Governo ed economia | in corso | **49 %** |
| 4 | Diplomazia e guerra | in corso (eserciti, movimento, battaglie terrestri, diplomazia con trattati) | **57 %** |
| 5 | Profondità strategica | non iniziata | **0 %** |
| 6 | Storia e mondo dinamico | iniziata (infrastruttura, successioni) | **41 %** |
| 7 | Intelligenza artificiale | in corso (economia, esercito di base, diplomazia, obiettivi strategici) | **51 %** |
| 8 | Interfaccia, qualità e rilascio | iniziata | **16 %** |

Media semplice delle otto fasi: circa **48 %**. È un indicatore di
avanzamento, non una stima dei tempi.

---

## 1. Fondamenta e mondo — 74 %

Stato: **in corso.** Motore, mappa, province, scenario del 1444, stemmi e menu
esistono e sono verificati tecnicamente; mancano i confini storici, la
revisione umana e il controllo di versione.

Funzionalità pianificate e stato (dettaglio per voce in `FOUNDATION_AUDIT.md`, sezione 5):

| Area | Peso | Completezza | Note |
|---|---:|---:|---|
| Audit tecnico e stabilizzazione | 20 | 82 % | build, test, dipendenze, avvio verificati; `docs/architecture.md` allineato al codice (1.1B); CI preparata ma mai eseguita; nessun commit |
| Mappa mondiale e province | 30 | 78 % | 2934 province terrestri + 144 zone marittime, id stabili, adiacenze, navigazione; confini **moderni**, non del 1444 |
| Nazioni e scenario storico | 30 | 65 % | 300 nazioni, proprietà di ogni provincia, fonti; 205/300 capitali, 112/300 sovrani, 0 eredi, nessun dato per provincia |
| Identità visiva e schermate | 20 | 73 % | menu, scheda dello Stato, etichette, confini dinamici; simboli: 111/300 nazioni (43 ricostruzioni documentate, 68 a periodo incerto, 0 verificati storicamente), 189 segnaposti con motivo, inventario e pipeline riproducibile (fase 1.4, `docs/heraldry.md`); terreno Natural Earth e mappe tematiche (economia, religione, evoluzione) implementati e coperti da test della logica ma non ancora verificati a occhio ([docs/cartography.md](docs/cartography.md)), quindi il punteggio resta; manca la ricerca |

Implementate: motore C++20/SDL3/OpenGL 3.3; importazione ripetibile da Natural
Earth; formato e validatore delle province; topologia; zone marittime e rete di
navigazione; editor dei confini; dataset storico del 1444 con build ripetibile;
mappa politica; sistema araldico; menu principale.

Dipendenze: nessuna (è la base). Al suo interno: controllo di versione → CI;
fonti dei confini con licenza → confini del 1444 → revisione umana.

Prove: `scripts/build.ps1` (exit 0), 353 test, `aeternum_provinces validate`
(0 errori bloccanti), `aeternum_history validate` e `build --check`,
`aeternum_heraldry check`, `aeternum_provinces navigation --verify`.

Incoerenza chiarita (Fase 1.1B): `docs/roadmap.md` riportava «Aosta
ridisegnata sul confine moderno», mentre il record di Aosta è
`generation_method: automatic`. La cronologia del record mostra che la modifica
manuale sul confine ISTAT 2026 è stata sostituita dalla ricostruzione del set
pilota da Natural Earth admin-1. I dati non sono stati toccati; la
documentazione ora lo dice. Resta da decidere se ripetere la modifica con
l'editor (il backup `italia_pilota/backups/provinces-20261023-134458.geojson.bak`
potrebbe contenerla, non è stato verificato; è solo locale, perché i `.bak`
sono esclusi dal repository).

## 2. Campagna giocabile — 93 %

Stato: **in corso.** Si può avviare una partita, scegliere uno Stato, far
scorrere il tempo, prendere decisioni economiche, ricevere le notifiche di ciò
che accade, salvare e caricare. Manca una vera fine partita.

Ciclo di gioco verificato il 26 ottobre 2026 (primo gameplay funzionante):
`tests/test_gameplay.cpp` (7 test: avvio per lo Stato scelto, pausa, conti
mensili e notifiche, decisione con requisiti, costi ed effetti, IA delle altre
nazioni, coerenza su 36 mesi, salvataggio e ripresa identica) e una sessione
reale nel gioco dal menu (`artifacts/gameplay-loop/`: script, schermate).

| Funzionalità | Peso | Stato | Punteggio | Prove |
|---|---:|---|---:|---|
| Motore del tempo: calendario, sistemi giornalieri/mensili/annuali, eventi programmati, casualità con seme, determinismo | 25 | completata e verificata | 1 | `src/sim/`, `test_sim_engine.cpp`, `test_simulation.cpp`, `docs/simulation.md` |
| Controlli del tempo nel gioco: pausa, cinque velocità, data | 10 | completata e verificata | 1 | `data/rules/time.json`; prova con tasti reali (Fase 3.1) |
| Salvataggi: formato versionato, scrittura atomica, migrazione 1→2, F5, automatico, «Carica Partita» | 20 | completata e verificata | 1 | `src/sim/save.*`, `test_save.cpp` |
| Scelta dello Stato e azioni del giocatore | 15 | completata e verificata | 1 | `GameState::player`, azioni economiche, test |
| Ritorno al menu e ripresa della partita (Esc, F10) | 5 | completata e verificata | 1 | prova con tasti reali (Fase 3.1) |
| Simulazione accelerata senza finestra | 5 | completata e verificata | 1 | `aeternum_sim run --until 1821-12-31` |
| Fine partita | 10 | parziale | 0,3 | data finale 1821-12-31 configurata e usata dalla simulazione; nessuna schermata di fine né condizioni (stima) |
| Notifiche e registro degli avvenimenti | 10 | completata e verificata | 1 | `src/sim/journal.*`, avvisi sotto la barra, registro (tasto J); `test_gameplay.cpp`; sessione reale con salvataggio e caricamento |

**Priorità 4 — Salvataggi, scenari e struttura della partita.**
4.1 (9 dicembre 2026, architettura e affidabilità dei salvataggi,
[rapporto](docs/reports/PHASE_4_1_SAVE_FOUNDATION_REPORT.md)): **completata con riserve**, in attesa di revisione.
Un caricamento che fallisce durante la ricostruzione non distrugge più la partita in corso (`complete_load`, prima della
sostituzione). Rifiutati prima di diventare una partita: id ripetuti, file vuoti, file oltre 1 GiB. La sostituzione del
file ora è durevole. Il tesoro passa intatto fra Stati con la stessa valuta. Formato invariato (36); formati 1–35
ancora caricati. `tests/test_save_foundation.cpp`. Riserve: percorso POSIX non provato, checksum diverso solo avviso,
nessun test automatico del livello applicazione.
4.2 (9 dicembre 2026, versionamento e compatibilità,
[rapporto](docs/reports/PHASE_4_2_SAVE_COMPATIBILITY_REPORT.md)): **completata con riserve**, in attesa di revisione.
La catena delle migrazioni è ora un registro di 35 passi (`save_migrations()`, `kOldestSaveFormat`), con lo stesso
comportamento di prima. Ogni caricamento ha un resoconto (formato, passi, durata) e una riga nel log tecnico. Un passo
che fallisce viene rifiutato (`MigrationFailed`) senza toccare il file né la partita in corso. Un numero di formato fuori
scala o non intero non viene più letto come un formato noto. Matrice dei formati 1–36 con caricamento, invarianti,
dati, file intatto, determinismo e 30 giorni di prosecuzione (`tests/test_save_compatibility.cpp`). Formato invariato
(36). Riserva: solo 36 e 26 sono file scritti da un gioco, gli altri sono fixture sintetiche documentate.
4.3 (10 dicembre 2026, gestione dei salvataggi dall'interfaccia,
[rapporto](docs/reports/PHASE_4_3_SAVE_UI_REPORT.md)): **completata con riserve**, in attesa di revisione.
- «Carica partita» ora ha un elenco e una scheda del file scelto: un clic sceglie, «Carica» carica dopo una conferma se
  c'è una partita in corso, «Elimina…» elimina dopo una conferma.
- Ogni file ha uno stato: compatibile, con migrazione, con avvisi, non supportato o corrotto (`save_compatibility`, dal
  registro di 4.2).
- Nuovi ordini: per nome, per data di gioco, per dimensione.
- «Salva» ha «Sovrascrivi…» e «Nuovo salvataggio»; una collisione che differisce solo per le maiuscole sovrascrive il
  file esistente invece di crearne un secondo.
- L'eliminazione è sicura: solo file `.json` della cartella, percorsi canonici, mai cartelle o collegamenti
  (`delete_save`).
- `tests/test_save_management.cpp`, più gli script del gioco reale in `artifacts/phase-4.3`. Formato invariato (36).
- Riserve: l'elenco legge ogni file per intero la prima volta; il caso del collegamento simbolico non è stato eseguito
  su questo account.
4.4 (14 dicembre 2026, salvataggi automatici, rotazione e recupero,
[rapporto](docs/reports/PHASE_4_4_AUTOSAVE_RECOVERY_REPORT.md)): **completata con riserve**, in attesa di revisione.
- Opzioni: autosave attivo o no, ogni 1, 3, 12 o 60 mesi di gioco, da 2 a 10 copie (predefinito: ogni anno, 5 copie).
- Autosave solo al punto sicuro fra due giorni, da un'istantanea su un altro thread, uno alla volta; una scadenza che
  trova una scrittura in corso viene salvata al primo punto libero, senza coda.
- File in `autosaves/`, per flusso (`auto-<flusso>-<progressivo>-<data>.json`); l'identificativo del flusso sta solo
  nei nomi e nel marker, fuori dal formato.
- Rotazione solo dopo che il nuovo file è stato scritto e ricaricato con la stessa checksum; mai toccati salvataggi
  manuali, altri flussi, cartelle o collegamenti.
- Marker di sessione e domanda «Recuperare la partita precedente?» dopo un'interruzione, con ripiego sull'autosave
  precedente se il più recente è danneggiato.
- Catalogo letto su un altro thread con cache («Verifica in corso»).
- `tests/test_autosave.cpp` (43 test) e script del gioco reale in `artifacts/phase-4.4`. Formato invariato (36).
- Riserve: collegamento simbolico non eseguito; ribellione provata solo come condizione preparata; 20 file grandi
  restano in verifica per circa 13 s.

4.5 (14 dicembre 2026, architettura degli scenari storici,
[rapporto](docs/reports/PHASE_4_5_SCENARIO_ARCHITECTURE_REPORT.md)): **completata con riserve**, in attesa di revisione.
- Ogni scenario ha un manifesto `data/campaigns/<id>/scenario.json` (schema 1): id stabile, versione dei dati, data
  iniziale, moduli, provenienza generale, limiti, requisiti. `campaign.json` e la provenienza restano intatti.
- `world::load_scenario` e `world::validate_scenario` (errori, avvisi, informazioni) leggono e controllano uno
  scenario; `aeternum_sim scenario ID` lo verifica senza avviarlo.
- `sim::start_scenario` costruisce la nuova partita come candidata a parte: la partita in corso cambia solo se la
  costruzione riesce. Usata dal gioco e da `aeternum_sim run`.
- La natura di ogni dato (documentato, ricostruzione, approssimazione, originale AETERNUM, sconosciuto) viene dai file
  di provenienza esistenti.
- `world_1444` e `demo_1444` danno le stesse checksum di prima. `tests/test_scenario.cpp` (38 test). Formato
  invariato (36).
- Riserve: eserciti e tesori espliciti provati solo con fixture; testi e regole che dicono «1444»; laboratorio ed
  esportatore usano ancora la sequenza precedente, con lo stesso risultato.

4.6 (14 dicembre 2026, date iniziali e catalogo degli scenari,
[rapporto](docs/reports/PHASE_4_6_SCENARIO_CATALOG_REPORT.md)): **completata con riserve**, in attesa di revisione.
- Catalogo unico sui manifesti della 4.5 (`world::ScenarioCatalog`): ricerca, ordinamento per data reale e per nome,
  filtri; l'elenco legge solo i manifesti, la scheda valida lo scenario quando si apre.
- Tre stati separati: tecnico, storico, giocabilità. `demo_1444` resta dimostrativo («sperimentale»).
- Nuova data giocabile: **Italia, 1º gennaio 1492** (`italia_1492`, 19 Stati, 50 province), dalla pipeline storica
  ora parametrizzata per dataset, con fonti citate; 0 errori e 0 avvisi del validatore.
- Pagina «Scenari» nel gioco; la scelta conserva id, data, versione dei dati e impronta per la 4.7.
- `world_1444` e `demo_1444` con le stesse checksum. `tests/test_scenario_catalog.cpp` (37 test). Formato invariato (36).
- Riserve: scenario regionale, non mondiale; nessun dato rivisto da una persona; nessuno scenario al 1618, 1648, 1700
  o 1815.

4.7 (14 dicembre 2026, selezione della nazione e avvio,
[rapporto](docs/reports/PHASE_4_7_COUNTRY_SELECTION_REPORT.md)): **completata con riserve**, in attesa di revisione.
- Modello di selezione separato (`game::CountrySelection`: evidenziata / confermata, id, versione, impronta e data
  dello scenario); prima dell'avvio `check_launch` ricontrolla scenario, versione, impronta e Stato, poi la nazione
  passa a `sim::start_scenario` tramite `Setup::player`. Se l'avvio fallisce la partita in corso resta intatta.
- Mappa: province dello Stato, senza titolare, fuori dallo scenario (grigio), acque, Stati non avviabili; per
  `italia_1492` l'esterno non è selezionabile e la vista si inquadra sulle 50 province.
- Elenco con ordinamento per nome e per territorio; scheda in cinque blocchi (politica, territorio, forze armate,
  economia, diplomazia) solo con dati dello scenario, il resto «Non disponibile».
- Revisione di OpenGS, OpenVic, gs-map-editor (MIT) e Age-Of-History (GPL-3.0, solo studiato): nessun codice esterno
  importato ([registro](docs/THIRD_PARTY_COMPONENTS.md)).
- Checksum di `world_1444` e `demo_1444` invariate. `tests/test_country_selection.cpp` (46 test + benchmark).
- Riserve: prova manuale del proprietario non fatta; flotte e dinastie assenti dallo schema dello scenario; nomi
  moderni di orientamento sopra le aree grigie.

4.8 (15 dicembre 2026, identità della campagna,
[rapporto](docs/reports/PHASE_4_8_CAMPAIGN_IDENTITY_REPORT.md)): **completata con riserve**, in attesa di revisione.
- Ogni partita ha un id stabile e casuale in `meta.campaign` (fuori dalla checksum, dentro il sigillo d'integrità), con
  nome, data di creazione e origine (scenario, versione, impronta, data, nazione e nome all'avvio, seme). Salvataggi
  manuali e automatici condividono l'id; una nuova partita ne riceve uno nuovo.
- Nazione iniziale e Stato corrente separati; l'identità resta dopo rinomina, cambi di regime, perdita di territorio,
  annessione o fine dello Stato.
- File precedenti: id ricavato in modo stabile dall'impronta, stato «precedente alla 4.8», nessun dato inventato.
- Pagine Salva e Carica della 4.3 con nome, rinomina, origine e salvataggi collegati. Formato invariato (36),
  checksum invariate. `tests/test_campaign_identity.cpp` (37 test + benchmark).
- Riserve: la rinomina si scrive al salvataggio successivo; nessuna ramificazione (due sessioni dallo stesso file
  condividono l'id); prova manuale del proprietario non fatta.

4.9 (15 dicembre 2026, integrazione e finalizzazione della Priorità 3,
[rapporto](docs/reports/PHASE_4_9_INTEGRATION_FINALIZATION_REPORT.md)): **completata con riserve**, in attesa di
revisione. **Priorità 3 completata con riserve**, subordinata alla revisione del proprietario.
- Percorso completo (scenario → nazione → partita → salvataggio → caricamento → prosecuzione) giocato con la build
  Release in `world_1444`, `demo_1444` e `italia_1492`, a 4 risoluzioni; 8 percorsi E2E in
  `tests/test_integration_p49.cpp`.
- Corretto un arresto del gioco: un file con `"$format"` non testuale faceva cadere la lettura dell'elenco.
- 10 file non validi caricati dal gioco: la partita in corso resta intatta. 4 errori di scrittura simulati: il file
  precedente resta.
- Un salvataggio cambiato da un'altra sessione non viene più sovrascritto in silenzio. Nuova domanda «Sovrascrivi
  comunque»; rifiuto se il file cambia mentre la domanda è aperta.
- Nome della campagna non ancora salvato segnalato nella pagina e nelle domande d'uscita; nome legacy «provvisorio»;
  righe non caricabili titolate dal nome del file.
- Suite CI e Release: 1948 test, 1929 passati, 19 benchmark o diagnostici saltati, 0 falliti. Checksum invariate.
  Formato invariato (36).
- Registro unificato delle riserve 4.1–4.9 nel rapporto (sezione P). Aperte:
  - chiusura con la X della finestra, che perde un nome non salvato;
  - POSIX e interruzione di corrente non provati;
  - fixture sintetiche per i formati diversi da 26 e 36;
  - più sessioni sullo stesso flusso di autosave;
  - prova manuale del proprietario.

4.9B (16 dicembre 2026, salvataggi concorrenti e chiusura sicura,
[rapporto](docs/reports/PHASE_4_9B_SAVE_SAFETY_REPORT.md)): **revisione favorevole del proprietario** (16 dicembre
2026). Ultima suite CI completa sul codice definitivo, con build pulita: 1951 test, 1932 passati, 19 saltati, 0
falliti, 0 disattivati.
**Priorità 3 completata con riserve**, in attesa delle prove manuali del proprietario, rinviate alla fine della
macrofase. Priorità 4 non iniziata.
- F5 con le stesse garanzie dei salvataggi manuali: versione del file (hash dei byte), blocco fra processi attorno a
  controllo e scrittura, domanda Annulla / Salva con un nuovo nome / Sovrascrivi comunque.
- Autosave: ogni flusso ha un proprietario; una seconda sessione apre il suo flusso, stesso id campagna. Marker di
  sessione con proprietario: niente recupero falso.
- Ogni uscita (X, Alt+F4, Esci, Abbandona) con modifiche non salvate chiede Salva / Esci senza salvare / Annulla; esce
  solo se il salvataggio riesce.
- Provato con processi reali concorrenti e con eventi di chiusura reali di SDL3, Release, 4 risoluzioni: 52 processi,
  0 fallimenti. Suite CI e Release: 1951 test, 1932 passati, 19 saltati, 0 falliti. Checksum invariate.
- Riserve risolte: R-4.9-1, R-4.9-2, R-4.9-3. Nuove: R-4.9B-1…7 (blocco solo fra sessioni del gioco, POSIX non
  eseguito, seconda sessione senza marker, Alt+F4 senza tastiera fisica).

Fasi successive: non iniziate.

Dipendenze: Fase 1 (mappa, scenario, menu).

## 3. Governo ed economia — 63 %

Stato: **in corso.** Esiste un'economia mensile con valori di progetto, non
storici.

| Funzionalità | Peso | Stato | Punteggio | Prove |
|---|---:|---|---:|---|
| Sviluppo delle province e conti mensili voce per voce | 20 | completata e verificata | 1 | `src/sim/economy.*`, `test_economy.cpp`, `test_economy_balance.cpp`, `docs/economy.md` |
| Tasse, stabilità, prestiti, bancarotta, investimenti | 15 | completata e verificata, bilanciata (fase 3.1) | 1 | stessi test; studio di 60 mesi e 50 anni in `docs/reports/economy/` |
| Scheda «Economia» con azioni reali | 10 | completata e verificata | 1 | `src/game/economy_card.*`: costo, rendita e rientro dell'investimento, interessi del prestito, credito sospeso |
| Popolazione | 15 | assente | 0 | nessun dato per provincia |
| Governo: leggi, riforme, corte, legittimità | 15 | parziale, **non provata in partita** | 0,3 | politica interna ([docs/politics/README.md](docs/politics/README.md)): 13 regimi con istituzioni proprie, fazioni, famiglie e persone generate, tre livelli di crisi, rivolte e cambi di regime, gruppi sociali ricavati dall'economia, decisioni con conseguenze; logica coperta da `test_politics.cpp` e da studi di 100 anni (`docs/reports/politics/`); dal 2 dicembre 2026 (brief «Fase 3.1 — Sistema politico e identità degli Stati», [PHASE_3_1_REPORT.md](docs/reports/phase-3.1/PHASE_3_1_REPORT.md), completata con riserve) Stato, governo, dinastia, nome e ideologia separati: 21 regimi classificati, 13 transizioni con requisiti, nomi con storia, ideologie con anno di introduzione, eventi politici salvati (formato 28), sezioni «Stato e governo», «Cronologia politica» e «Cambi di regime» nella scheda Politica, `test_statehood.cpp`; mai vista a schermo né giocata, leggi e riforme puntuali assenti (stima del punteggio) |
| Edifici | 10 | assente | 0 | — |
| Commercio | 15 | parziale: valute (fase 1), merci e mercati (fase 2), rete e flussi (fase 3), embarghi (3.1), mercanti, credito e contratti (fase 4), dazi, concessioni e trattati (fase 5), integrazione, scala e crisi (fase 6), **non provato in partita né collaudato a lungo** | 0,9 | [docs/currency.md](docs/currency.md), [docs/goods.md](docs/goods.md), [docs/trade.md](docs/trade.md), `test_currency.cpp`, `test_goods.cpp`, `test_trade.cpp`; flotte, tempi di viaggio, dazi e compagnie assenti; i cereali non viaggiano nel mondo del 1444 con i parametri attuali (stima del punteggio) |

**Fase 3.1 — bilanciamento dell'economia iniziale (27 ottobre 2026,
verificata).** Strumento riproducibile `aeternum_sim economy`
(`src/sim/economy_study.*`) e rapporti prima/dopo sullo stesso campione di 13
Stati del 1444. Corretti: investimenti che non si ripagavano (60 anni →
12 anni allo sviluppo base, rendimenti decrescenti), tasse alte sempre
convenienti (stabilità 5 % → 10 % per punto), prestito minimo sproporzionato per
i piccoli Stati, bancarotta che annullava gli arretrati ogni mese e lasciava
tenere ciò che era stato comprato a debito (ora una volta sola, 60 mesi senza
credito), IA che investiva in perdita o con debiti. 0 anomalie contabili prima e
dopo; 10 nuovi test. Dettagli e numeri: `docs/economy.md`.

Problema noto: il denaro si accumula (tesoro complessivo ×5 in 60 mesi, ×90 in
50 anni) perché, raggiunto il limite di convenienza degli investimenti, non ci
sono spese ricorrenti: arriveranno con il mantenimento militare.

Dipendenze: Fase 2 (motore del tempo); popolazione e sviluppo storici
richiedono dati per provincia con fonti (Fase 1).

## 4. Diplomazia e guerra — 57 %

Stato: **in corso.** Movimento su percorsi minimi (Boost Graph Library) e,
dalla fase 4.4A (27 ottobre 2026, `docs/military.md`), reclutamento con
addestramento, eserciti di reggimenti per tipo, comandanti generati, guerre
come relazioni, battaglie terrestri giornaliere, ritirate, rinforzi e
occupazione. **La guerra non è completa**: mancano assedi, trattati di pace
con condizioni, flotte, diplomazia e alleati in guerra.

| Funzionalità | Peso | Stato | Punteggio | Prove |
|---|---:|---|---:|---|
| Relazioni e azioni diplomatiche | 20 | parziale | 0,65 | opinione da relazioni, religione, cultura, confini e fatti della partita; alleanze con consenso, rottura, doni, tregue; patti di non aggressione con scadenza, matrimoni dinastici, denunce, proposte dell'IA al giocatore con risposta, cronologia con i motivi, salvati nel formato 6 ([docs/diplomacy.md](docs/diplomacy.md), `test_diplomacy.cpp`, `Diplomacy2.*` in `test_dynasty.cpp`, partita reale in `artifacts/diplomacy/` per la parte del formato 5); patti, matrimoni e proposte non ancora provati in una partita giocata; nessun trattato con condizioni né casus belli (stima del punteggio) |
| Eserciti e loro mantenimento | 20 | quasi completa | 0,85 | fanteria e cavalleria da dati (artiglieria bloccata dalla tecnologia), addestramento con tempo, costo e annullamento con rimborso, limite, mantenimento per tipo, rinforzi pagati, morale, dividi/unisci/stacca/sciogli, comandanti generati, salvataggio formato 4 (`test_land_warfare.cpp`); mancano logoramento, riserve di uomini (non ci sono dati di popolazione), tecnologia (stima del punteggio) |
| Movimento sul grafo delle adiacenze | 15 | completata e verificata, senza terreno | 0,9 | A\* e Dijkstra di Boost confrontati con un calcolo indipendente su province reali; pausa, velocità, ricalcolo, salvataggi; partita reale con schermate (`artifacts/military-movement/`); il terreno non esiste nei dati |
| Guerre, battaglie, assedi | 20 | parziale | 0,5 | guerre come relazioni (le 15 del 1444 e quelle dichiarate), nessun attacco senza guerra, battaglie giornaliere con la casualità della partita, ritirate, distruzione, occupazione separata dalla proprietà (`test_land_warfare.cpp`, 110 battaglie in 5 anni di `aeternum_sim run`, partita reale in `artifacts/land-warfare/`); **assedi assenti** (le capitali non si occupano), niente terreno, punteggio di guerra né alleati che intervengono (stima del punteggio) |
| Flotte e movimento navale | 10 | assente | 0 | gli eserciti non attraversano il mare: la rete marittima della Fase 2.4 non è usata |
| Trattati di pace e cessioni | 15 | parziale | 0,2 | pace bianca accettata o rifiutata in base al punteggio di guerra e alla durata, con tregua di 60 mesi; nessuna cessione né condizione |

Dipendenze: Fase 2 (tempo), Fase 3 (economia per il mantenimento); confini del
1444 (Fase 1) perché adiacenze e fronti dipendono da essi.

## 5. Profondità strategica — 0 %

Stato: **non iniziata.**

Funzionalità pianificate: tecnologia e istituzioni; religione e cultura come
meccaniche (conversione, tolleranza, accettazione); personaggi, sovrani, eredi
e dinastie; ribellioni e stabilità interna; colonizzazione delle terre senza
Stati; mappe tematiche collegate a queste meccaniche.

Implementate (logica, non ancora provata in partita): politica interna con crisi, rivolte e
rivoluzioni che derivano dalla simulazione ([docs/politics/README.md](docs/politics/README.md)).
Dal 3 dicembre 2026 (brief «ED-3.2 — Ribellioni, rivolte e guerre civili»,
[ED_3_2_REPORT.md](docs/reports/phase-ed-3.2/ED_3_2_REPORT.md), proposta come completata con riserve, in attesa di
revisione): malcontento per provincia con cause registrate, movimenti di opposizione che nascono, si diffondono, si
uniscono e si dividono, insurrezioni con eserciti del sistema militare esistente, controllo ribelle senza cambio di
proprietario, guerre civili con governo rivale, azioni del governo e IA, esiti verificabili, salvataggio nel formato 29,
scheda «Rivolte» e tratteggio sulla mappa, `test_rebellion.cpp`. Nessuno Stato nuovo: la fondazione è ED-3.3. Mai vista
a schermo né giocata.
Dal 3 dicembre 2026 (brief «ED-3.3 — Nascita e dissoluzione delle nazioni»,
[ED_3_3_REPORT.md](docs/reports/phase-ed-3.3/ED_3_3_REPORT.md), proposta come completata con riserve, in attesa di
revisione; ED-3.4 non iniziata): Stati nati in partita nel registro della campagna con tag permanenti `N###` mai
riutilizzati, fondazione transazionale (vittoria indipendentista, dichiarazione di una regione autonoma, crollo,
secessione concessa), esilio distinto dalla dissoluzione, successori e continuità, unificazione (assorbimento o nuovo
Stato), restaurazione con nuovo tag, riconoscimento internazionale, formato di salvataggio 30, scheda «Stato»,
`test_state_formation.cpp` (31 test sui 48 scenari). Riserva principale: in 3 campagne di 20 anni nessuno Stato nasce
da solo con il bilanciamento attuale di ED-3.2; federazioni e IA delle trasformazioni volontarie assenti. Mai vista a
schermo né giocata.
Dal 4 dicembre 2026 (brief «ED-3.2B — Calibrazione dell'evoluzione indipendentista»,
[ED_3_2B_REPORT.md](docs/reports/phase-ed-3.2b/ED_3_2B_REPORT.md), proposta come completata con riserve, in attesa di
revisione; ED-3.4 non iniziata): misura della catena malcontento → movimento → insurrezione → autonomia → indipendenza
su 500 anni-mondo ordinari, 810 di crisi e 24 guerre (banco `bench_rebellion_balance.cpp`); corretti difetti
strutturali (l'autonomia cancellava la regione, ribelli vincenti che accettavano un compromesso, guerre civili eterne,
forze contate anche all'estero), con accordo d'indipendenza per le regioni già autonome e riattivazione delle regioni.
Riserva principale: nelle campagne ordinarie del 1444 nessuno Stato nasce, perché l'unica causa indipendentista
disponibile è la cessione per trattato; non è stato forzato.
Dal 4 dicembre 2026 (brief «ED-3.4 — Evoluzione dinamica dell'araldica»,
[ED_3_4_REPORT.md](docs/reports/phase-ed-3.4/ED_3_4_REPORT.md), proposta come completata con riserve, in attesa di
revisione; ED-3.5 non iniziata): identità araldica con id permanente separato dalla sigla, versioni mai riscritte e
cronologia; provenienze distinte (storico, ricostruzione, originale, provvisorio, derivato, ripristinato); catalogo
controllato e composizione originale deterministica con regole cromatiche e controllo di somiglianza; cambi di casata
(scudetto dinastico), di regime (nessun effetto, variante, nuovo emblema, ripristino), Stati nati in partita, unioni,
successori e restaurazioni; varianti e bandiera distinta; scheda «Simbolo», mappa aggiornata, formato di salvataggio
31; registro di provenienza e licenze (`data/heraldry/provenance_register.md`: 171 asset su 329 con licenza da
verificare, 3 output di Figma AI classificati come ricostruzioni); `test_heraldry_evolution.cpp`. Vista a schermo con
eventi provocati da script, non giocata.
Dal 4 dicembre 2026 (brief «ED-3.5 — Evoluzione territoriale e geopolitica»,
[audit](docs/reports/ED_3_5_TERRITORIAL_AUDIT.md) e [rapporto](docs/reports/ED_3_5_TERRITORIAL_REPORT.md), proposta
come completata con riserve, in attesa di revisione; ED-3.6 non iniziata): modulo `sim/territory` sopra
`ProvinceState` (nessun secondo registro dei proprietari); un solo trasferimento di sovranità atomico
(`transfer_provinces`: validazione, ripristino, controllo, cessioni, capitali, rivendicazioni ottenute) usato da trattati,
fondazioni, unificazioni, incorporazioni e strumento sviluppatore; cronologia territoriale per evento con causa,
categoria, trattato ed evento politico; registro delle rivendicazioni con origine, date, scadenza, stato e risoluzione;
stato territoriale derivato; continuità, exclavi ed enclavi sui confini terrestri reali; invarianti territoriali;
ritorno forzato degli eserciti anche dopo una cessione; scheda «Territorio» e righe territoriali del pannello
provincia; formato di salvataggio 32 con migrazione dal 31; `test_territory.cpp`, `bench_territory.cpp`. Vista a
schermo con scenari forzati da script, non giocata.
Dal 4 dicembre 2026 (brief «ED-3.6 — Diplomazia e riconoscimento internazionale»,
[audit](docs/reports/ED_3_6_DIPLOMATIC_AUDIT.md) e [rapporto](docs/reports/ED_3_6_DIPLOMATIC_REPORT.md), proposta
come completata con riserve, in attesa di revisione; ED-3.7 non iniziata): modulo `sim/treaties` sopra le relazioni
esistenti (l'alleanza resta la verità, il trattato la documenta; ogni tregua ha un trattato di pace); registro dei
trattati in vigore con ciclo di vita, clausole, causa, provenienza e archivio limitato; alleanze, patti di non
aggressione, accesso militare direzionale, garanzie, accordi commerciali ed embarghi nello stesso registro; violazioni
registrate con clausola e reazione; fiducia direzionale e periodi di attesa dopo un rifiuto o una rottura;
riconoscimento bilaterale e direzionale, richiedibile, concedibile e revocabile, anche verso gli Stati dello scenario
(solo come revoca esplicita, nessun dato storico inventato); rivendicazioni per cessione, restaurazione e successione
con scadenza, e rinuncia come clausola di pace; peso della continuità nel costo delle cessioni; IA diplomatica
deterministica (`treaty_ai`); chiusura della diplomazia di uno Stato dissolto; scheda «Trattati» e sezione
«Riconoscimento»; invarianti diplomatiche; formato di salvataggio 33 con migrazione dal 32;
`test_diplomacy_ed36.cpp`, `bench_diplomacy.cpp`. Vista a schermo con scenari forzati da script, non giocata.
Dal 7 dicembre 2026 (brief «ED-3.7 — Memoria storica e cronologia mondiale»,
[audit](docs/reports/ED_3_7_CHRONICLE_AUDIT.md) e [rapporto](docs/reports/ED_3_7_CHRONICLE_REPORT.md), proposta
come completata con riserve, in attesa di revisione; ED-3.8 non iniziata): modulo `sim/chronicle`, cronologia unica
solo in aggiunta che indicizza i fatti dei registri di dominio (politici, territoriali, trattati, violazioni,
riconoscimenti, araldica, battaglie, guerre, crisi) con fonte, provenienza, attendibilità e istantanea dei nomi;
avvio come «situazione iniziale della campagna», nessuna fondazione per gli Stati del 1444; episodi, eventi
collegati, lacune dichiarate, nessun limite; mappa politica a una data passata; finestra «Cronologia del mondo»
(tasto L) con filtri, ricerca, periodi e pagine, cronologia dello Stato e storia della provincia; formato di
salvataggio 34 con migrazione dal 33; `test_chronicle.cpp`, `bench_chronicle.cpp`. Vista a schermo con script, non
giocata a mano.
ED-3.7B (7 dicembre 2026, manutenzione dopo ED-3.7, [rapporto](docs/reports/ED_3_7B_STABILIZATION_REPORT.md)):
proposta come completata con riserve, in attesa di revisione; ED-3.8 non iniziata. Corretta la deriva dopo il
caricamento (il percorso delle marce, ora salvato: formato 35), importanza degli eventi per portata, correzioni minori
della cronologia; prova manuale con mouse e tastiera non eseguita.
ED-3.8 (7 dicembre 2026, ultima fase della Macrofase 3, [rapporto](docs/reports/ED_3_8_INTEGRATION_REPORT.md)):
proposta come completata con riserve, in attesa di revisione; nessuna fase successiva iniziata. Modulo `sim/strategy`
e sistema mensile `strategy` tra Stati e diplomazia: memoria storica degli Stati ricavata dalla cronaca (decadimento
senza cancellazione, provenienza, attendibilità; nessun sistema di conoscenza) e un obiettivo strategico per Stato
che orienta le decisioni esistenti; formato di salvataggio 36 con migrazione dal 35, avviso per i salvataggi di
formato 34 con eserciti in marcia; corretta la validazione dei trattati oltre il termine prima del primo del mese
(da ED-3.6). 10 campagne organiche (3 da 100 anni, 7 da 50) e 10 controlli di continuità; `test_strategy.cpp`,
`bench_strategy.cpp`. Riserve: prova manuale dei 23 controlli della cronologia non eseguita dal proprietario; nessuno
Stato nato o finito e nessuna alleanza rotta nelle campagne organiche (come in ED-3.7B).
ED-3.9 (9 dicembre 2026, revisione delle riserve, [rapporto](docs/reports/ED_3_9_RESERVATION_CLOSURE_REPORT.md)):
proposta come completata con riserve, in attesa di revisione; nessuna macrofase successiva iniziata. Registro di 85
riserve di ED-3.1–3.9 (RES-031-001 … RES-039-003) con stato e prova; corretti la conversione del tesoro fra valute
nelle dissoluzioni e nelle unioni, i nomi dei nuovi Stati e delle capitali (dalla mappa, non dagli id), la
classificazione dei 3 simboli di Figma AI (`ai_reconstruction`, «immagine generata con AI», anche nei salvataggi
precedenti) e gli id grezzi delle casate nell'interfaccia. Formato di salvataggio invariato (36). 8 campagne
(5 da 100 anni, 3 da 50) con 0 violazioni e lo stesso checksum dopo il ricaricamento; prestazioni invariate rispetto
a ED-3.8 (misurate con un binario non finale: vedi la rettifica nel rapporto, fase 4.1). Restano: prova manuale, licenze, tasse delle province occupate, nessuno Stato nato e nessuna alleanza rotta
da soli.
Un primo livello di personaggi, sovrani, eredi e dinastie, con 7
tratti che agiscono sulla diplomazia ([docs/dynasties.md](docs/dynasties.md)).
Nessun volto: i governanti del 1444 sono nomi con identità da Wikidata, 170 entità
su 300 con un capo identificato ([docs/rulers.md](docs/rulers.md)).
La fase non ha ancora pesi per funzionalità: la percentuale resta 0 finché non
si definiscono. Le successioni sono contate nella Fase 6. Esistono come dati
culture e religioni a livello di Stato (300/300 e 299/300); i campi per
provincia esistono nel modello ma non sono valorizzati.

Dipendenze: Fasi 2 e 3; dati per provincia (Fase 1).

Prove: nessuna.

## 6. Storia e mondo dinamico — 41 %

Stato: **iniziata**: infrastruttura e successioni dei sovrani.

| Funzionalità | Peso | Stato | Punteggio | Prove |
|---|---:|---|---:|---|
| Eventi programmati a una data nel motore | 15 | completata e verificata | 1 | `sim::Simulation::schedule`, test |
| Confini politici aggiornati al cambio di titolare | 10 | completata e verificata | 1 | `src/game/political_map.*`, test di aggiornamento incrementale |
| Eventi storici con fonti | 25 | assente | 0 | — |
| Successioni e morte dei sovrani | 20 | parziale | 0,8 | corti per i 300 Stati, eredi generati (detti tali: i dati non ne hanno), morte annuale dei personaggi generati, fine dei regni documentati alla data del dataset, successione per legge, crisi ed elezioni, salvate nel formato 6 ([docs/dynasties.md](docs/dynasties.md), `test_dynasty.cpp`, 68 successioni in 5 anni di `aeternum_sim run`); niente reggenze, nessuna verifica in una partita giocata (stima del punteggio) |
| Nascita e scomparsa di Stati | 15 | assente | 0 | — |
| Dati storici oltre il 1444 | 15 | assente | 0 | — |

**Priorità 5 — Ricostruzione storica.**
5.1 (16 dicembre 2026, metodologia storica, fonti e provenienza dei dati,
[rapporto](docs/reports/PHASE_5_1_HISTORICAL_METHODOLOGY_REPORT.md)): **completata, in attesa di revisione del
proprietario.** Nessun dato storico nuovo nel gioco e nessun punteggio cambiato: è infrastruttura.
- Metodologia ([docs/history/HISTORICAL_METHODOLOGY.md](docs/history/HISTORICAL_METHODOLOGY.md)): 8 categorie
  epistemiche collegate alle 5 della Fase 4.5, confidenza per aspetto con `insufficient`, controversie, 12 relazioni
  territoriali non esclusive, 15 forme di autorità non solo statali, nomi ed endonimi, 9 stati di revisione con
  revisori umani e secondo revisore per i contenuti importanti.
- Registro fonti esteso (classe, tipo, supporto, lingue, edizione, ISBN e DOI controllati, archivio, dipendenze);
  livello di ricerca `aeternum-research/1` (`src/sources/research.*`) controllato da `aeternum_validate`, ancora
  senza file; collegamento facoltativo dai valori di gioco con compatibilità della categoria.
- Inventario preliminare delle risorse per 13 aree e licenze di 22 voci controllate da ricerca web (termini integrali
  non letti); nessuna risorsa nuova approvata o importata. Discrepanza da decidere sulla licenza di Seshat.
- 22 test nuovi su dati sintetici. Simulazione, salvataggi e assegnazioni territoriali invariati.
- Non iniziata in 5.1: ricostruzione di organizzazioni politiche.

5.2 (16 dicembre 2026, censimento e classificazione delle 1.217 province senza proprietario,
[rapporto](docs/reports/PHASE_5_2_PROVINCE_CENSUS_REPORT.md)): **completata con riserve, in attesa di revisione del
proprietario.** Nessun proprietario assegnato, nessuno Stato creato, simulazione e checksum invariati.
- Conteggio verificato per id: 1.217 su 2.934 province. Ogni provincia ha un record in
  `data/history/research/census_1444_*.json` (`aeternum-research/1`, sezione `census`), generato in modo
  deterministico da `scripts/history/census_1444.js` a partire dal dataset della Fase 2.5.
- Classificazione preliminare ([regole](docs/history/PROVINCE_CLASSIFICATION_RULES.md),
  [risultati](docs/history/PROVINCE_CENSUS_1444.md)): 1.176 abitate senza organizzazione politica identificata,
  5 disabitate con fonte esplicita, 36 non documentate; 0 organizzazioni politiche (A–E), 23 controversie aperte,
  **0 record approvati**. Fonti: solo Wikipedia in inglese; tutte le province restano da approfondire.
- 28 controlli `census.*` in `aeternum_validate`; in CI il job `sources` blocca cancellazioni e modifiche
  silenziose del livello di ricerca rispetto al commit di base (`scripts/check_research_history.sh`).
- 18 test nuovi (`test_province_census_p52.cpp`). Suite CI e Release: 1.972 superati, 19 saltati, 0 falliti.
- Decisioni aperte nel rapporto (revisori, fasi 5.4–5.8, area Europa orientale).

5.3 (16–17 dicembre 2026, modello delle organizzazioni politiche e delle forme di autorità,
[rapporto](docs/reports/PHASE_5_3_POLITICAL_ORGANIZATIONS_REPORT.md)): **completata con riserve, in attesa di revisione
del proprietario.** Nessuna organizzazione storica introdotta, simulazione e checksum invariati.
- [Modello](docs/history/POLITICAL_ORGANIZATIONS_MODEL.md): lo Stato è una tipologia fra dieci; organizzazione,
  forma di autorità, istituzioni, comunità culturale, controllo, rivendicazione e giurisdizione sono distinti; una
  comunità (`people`) non può avere caratteristiche o relazioni politiche.
- [Forme di autorità](docs/history/AUTHORITY_FORMS.md): 15 mantenute, `people` non è più una forma, 0 nuove
  forme, nuovo tipo di entità `political_organization`; 6 dimensioni descrittive.
- [Schema](docs/history/POLITICAL_ORGANIZATIONS_SCHEMA.md): estensione facoltativa di `aeternum-research/1`
  senza migrazione; una caratteristica per affermazione (provenienza per caratteristica), relazioni politiche e di
  continuità con oggetto, relazioni territoriali `jurisdiction` e `claimed`; 11 controlli `organization.*`.
- 23 test nuovi su 18 casi sintetici (`test_political_organizations_p53.cpp`). Suite CI e Release: 1.995 superati,
  19 saltati, 0 falliti. Controllo della storia in CI rivisto per POSIX e provato con `bash --posix`, non su Ubuntu.
- Non iniziata: la Fase 5.4.

5.3B (17–18 dicembre 2026, stabilizzazione del modello, integrità storica e strumenti open source,
[rapporto](docs/reports/PHASE_5_3B_STABILIZATION_REPORT.md)): **completata con riserve, in attesa di revisione del
proprietario.** Nessun dato storico reale, simulazione e checksum invariati (12 su 12).
- [Controllo fail-closed](docs/development/RESEARCH_HISTORY_CI.md) della cronologia di ricerca: nessun salto con
  baseline mancante, force push respinto, logica e validatore dal commit fidato, bootstrap con approvazione del
  proprietario (in sospeso); 36 casi avversariali superati sotto dash. Non ancora eseguito su GitHub; protezione di
  `main` non attiva (impostazioni da applicare a mano).
- [Validazione temporale](docs/history/POLITICAL_ORGANIZATIONS_TEMPORAL_VALIDATION.md) con severità Error / Warning /
  Info; 24 casi sintetici, 19 anomalie attese rilevate.
- [Catalogo versionato](docs/history/POLITICAL_ORGANIZATIONS_ENUMERATIONS.md) dei valori (140), unica fonte
  incorporata nel validatore; generatore di fixture deterministico nel repository.
- [Strumenti](docs/development/OPEN_SOURCE_DEV_TOOLS.md): actionlint, ShellCheck, shfmt adottati in CI con versioni e
  checksum fissati; Bats-core scartato.
- 12 test nuovi (`test_stabilization_p53b.cpp`). Suite CI e Release: 2.007 superati, 19 saltati, 0 falliti.
- Non iniziata: la Fase 5.4.

5.3C (18 dicembre 2026, attivazione GitHub, protezione del repository e verifica Ubuntu,
[rapporto](docs/reports/PHASE_5_3C_GITHUB_ACTIVATION_REPORT.md)): **completata con riserve, in attesa di revisione del
proprietario.** Nessun dato storico, simulazione e checksum invariati (12 su 12).
- Bootstrap `9b65cc3` approvato; `workflow_dispatch` con `base_sha` obbligatorio; 50 casi avversariali.
- Lavoro locale delle fasi ED-3.1–5.3C pubblicato sulla branch `phase/5.3c-github-activation`,
  [PR #1](https://github.com/francescoguarino799/AETERNUM-game/pull/1) aperta, non unita.
- Su Ubuntu (GitHub Actions) `research-history`, `tooling`, `sources` superati.
- Job del motore rossi: `bad_alloc` Linux preesistente; 3 test Windows senza dati di clima sul runner.
- `main` protetta e verificata sul server: PR obbligatoria, 4 controlli obbligatori, Code Owner, nessun force push né
  cancellazione, regole anche per gli admin. Revisore unico: la PR #1 non può essere unita senza un secondo revisore.
- Non iniziata: la Fase 5.4.

Dipendenze: Fase 2 (eventi), Fase 5 (personaggi), Fase 4 (guerre e trattati).

## 7. Intelligenza artificiale — 51 %

Stato: **in corso**: economia, un primo livello militare, la diplomazia e gli obiettivi strategici (ED-3.8).

| Funzionalità | Peso | Stato | Punteggio | Prove |
|---|---:|---|---:|---|
| IA economica (prestiti, tasse, investimenti), deterministica | 20 | completata e verificata | 1 | `src/sim/ai.*`, test `EconomicAiInvestsRepaysAndLeavesThePlayerAlone`, `docs/ai.md` |
| IA diplomatica | 20 | parziale | 0,6 | ogni Stato, un mese su tre, propone la pace se perde o è esausto, si allea con i vicini graditi, firma patti con vicini più forti, stringe matrimoni tra monarchie, dichiara guerra al vicino più debole che detesta, con le stesse azioni e gli stessi controlli del giocatore; i tratti del sovrano spostano soglie e probabilità; al giocatore fa proposte invece di decidere per lui; deterministica (`Diplomacy.WorldEvolvesWithoutThePlayerAndDeterministically`, `Dynasty.WorldWithCourtsStaysDeterministicAndTheAiLeavesThePlayerToDecide`, 5 anni di `aeternum_sim run`: 7 guerre, 17 paci, 18 alleanze, 17 patti, 12 matrimoni); nessun obiettivo a lungo termine (stima del punteggio) |
| IA militare | 25 | parziale | 0,35 | recluta ciò che può pagare, unisce gli eserciti, assume comandanti, in guerra marcia sul nemico più vicino e occupa, in pace torna a casa (`LandWarfare.MilitaryAiRecruitsWhatItCanPayAndFights`, partita reale con battaglia tra Milano e Venezia); guerre e paci ora le decide l'IA diplomatica, che confronta le forze in uomini; in battaglia non le confronta (stima del punteggio) |
| Obiettivi strategici | 20 | parziale | 0,5 | ED-3.8 ([rapporto](docs/reports/ED_3_8_INTEGRATION_REPORT.md)): un obiettivo per Stato fra sette (consolidare, sopravvivere, ricostruire, recuperare, contenere, espandere, conservare) con bersaglio, priorità, revisione annuale, tenuta minima e margine contro l'oscillazione, memoria storica ricavata dalla cronaca; agisce attraverso diplomazia, guerra, pace, ribelli e alleanze; salvato (formato 36); 10 campagne organiche di 50–100 anni con 0,008–0,013 cambi per Stato e anno (`test_strategy.cpp`). Nessuna interfaccia, nessun sistema di conoscenza, alleanze mai rotte da sole (stima del punteggio) |
| Difficoltà e prestazioni dell'IA | 15 | assente | 0 | — |

Dipendenze: ogni IA dipende dal sistema che governa (Fasi 3–6).

## 8. Interfaccia, qualità e rilascio — 16 %

Stato: **iniziata.** Fase UI-1 (27 ottobre 2026,
[docs/rmlui-evaluation.md](docs/rmlui-evaluation.md)): valutato RmlUi 6.3 con un
prototipo isolato e spento per impostazione predefinita (barra superiore,
pannello nazionale, tooltip con dati reali; `--rmlui`, F7), 10 test e una
partita reale; voto 7/10, raccomandato l'uso per i soli pannelli complessi a
condizioni precise. **RmlUi non è adottato**: il prototipo non cambia i
punteggi qui sotto.

Redesign della GUI, macrofase 2 della roadmap della GUI (novembre 2026, `docs/reports/gui/`): audit 2.1, design system 2.2 (token, Source Sans 3, decisione: componenti nativi), base dei componenti 2.2b e 2.2C (`src/ui`: contesto, livelli, layout, testo con crenatura e cifre tabellari, pulsanti, schede, pannello laterale ridimensionabile, aree scorrevoli virtualizzate, tooltip informativi, modali, icone Lucide con registro semantico, cornice a nove fette, scorciatoie centralizzate, scala unica). Fase 2.3 (9 novembre 2026, [PHASE_2_3_REPORT.md](docs/reports/gui/PHASE_2_3_REPORT.md)): guscio dell'applicazione — scene e pila delle pagine (`src/app/shell.*`), menu principale a 6 voci sui componenti con la mappa fisica del gioco come sfondo (il vecchio sfondo di licenza incerta non è più caricato), menu di pausa separato dal menu principale con simulazione sospesa, salvataggio rapido, opzioni e abbandono con conferma, preferenze persistenti con scrittura atomica (`src/app/preferences.*`), strumenti di sviluppo solo con `--debug` ([docs/main-menu.md](docs/main-menu.md)). Fase 2.4 (9 novembre 2026, [PHASE_2_4_REPORT.md](docs/reports/gui/PHASE_2_4_REPORT.md)): mappa e interazione — linee larghe con antialiasing e livelli di dettaglio dei confini, selezione e hover distinti, tratteggio delle occupazioni sfumato, nomi degli Stati che evitano ogni pannello e non spariscono sotto gli eserciti, un solo instradamento dei clic per componenti e superfici native, tooltip della mappa sul componente della libreria, mercati e collegamenti commerciali reali sulla mappa economica, legende con la data della partita e lo stato di revisione dei dati. Fase 2.5 (9 novembre 2026, [PHASE_2_5_REPORT.md](docs/reports/gui/PHASE_2_5_REPORT.md)): HUD globale — barra superiore, colonna di navigazione, minimappa, messaggi e toast sui componenti con una sola scala; indicatori cliccabili verso la scheda che li spiega e «Altro (N)» per quelli che non entrano; voci della colonna spente con il motivo, anche per l'osservatore; messaggi con letti e non letti per sessione e chiavi deterministiche (tasto M); componente Toast riusabile; nomi degli Stati sopra gli eserciti; 23 icone Lucide in più. Fase 2.6 (10 novembre 2026, [PHASE_2_6_REPORT.md](docs/reports/gui/PHASE_2_6_REPORT.md)): province e interfaccia territoriale — pannello della provincia sui componenti (titolare, controllo, territorio, economia, situazione militare, geografia dall'ambiente, confinanti cliccabili), selezione con clic e deselezione sul mare, confinanti e province del proprio Stato evidenziate in modo distinto, tooltip anche sulla mappa fisica, menu «Livelli» (confini delle province P, occupazioni O), una sola scala anche per i pannelli nativi. Fase 2.7 (10 novembre 2026, [PHASE_2_7_REPORT.md](docs/reports/gui/PHASE_2_7_REPORT.md)): pannello della nazione solo sui componenti (corte della simulazione, fatti con icone, rapporti cliccabili, immagine del territorio, conferma modale per le azioni irreversibili), pannello nativo e '--ui-components' rimossi, scheda «Provincia» tolta (righe tematiche e grafico evolutivo nel pannello della provincia), pannelli di sviluppo sulla scala unica, schermo intero verificato con una finestra visibile, fonti dei dati valutate ([PHASE_2_7_DATA_SOURCES.md](docs/reports/gui/PHASE_2_7_DATA_SOURCES.md)). Fase 2.8 (10 novembre 2026, [PHASE_2_8_REPORT.md](docs/reports/gui/PHASE_2_8_REPORT.md)): registro (con la casella dei messaggi, filtri e categorie dal log, letto e non letto, collegamenti agli Stati), esercito (stesse azioni di `run_army_action`), battaglia o assedio con le guerre dello Stato governato, legende politica e tematica, aiuto F1 a gruppi dalla tabella dei comandi e F3 a capo e scorrevole, tutti sui componenti; azioni spente raggiungibili con Tab e con il motivo visibile senza mouse in tutti i pannelli; timer GPU con query asincrone (`render::GpuTimer`) e 11 scene misurate. Selettore delle mappe non migrato (icone assenti nell'insieme Lucide). Fase 2.9 (10 novembre 2026, [PHASE_2_9_REPORT.md](docs/reports/gui/PHASE_2_9_REPORT.md)): selettore delle mappe sui componenti (icone Lucide mountain e history dalla stessa release, santuario originale per la religione; Tab, Invio, frecce), audit araldico nel gioco (112 Stati con simbolo, 0 errori di caricamento; armi Attendolo Sforza aggiunte con fonte e licenza, [PHASE_2_9_HERALDRY.md](docs/reports/gui/PHASE_2_9_HERALDRY.md)), guerre dello Stato governato viste in una partita reale (Impero ottomano) e corretto il «dichiarata da te» non fondato delle guerre dello scenario, modello del pannello della nazione riusato finché la partita non cambia (CPU del pannello da 2,6–3,3 a 0,5–0,8 ms). Fase 2.10 (10 novembre 2026, [PHASE_2_10_REPORT.md](docs/reports/gui/PHASE_2_10_REPORT.md)): ricerca araldica su Commons per tutti gli Stati senza simbolo (127 Stati con simbolo, 15 nuovi con fonte e licenza; inventario con classi documentarie A–D e file per le decisioni di una persona, ancora vuoto, [PHASE_2_10_HERALDRY_REVIEW.md](docs/reports/gui/PHASE_2_10_HERALDRY_REVIEW.md)), disegno della scheda Guerra da 1,9 a 0,6 ms (accorciamento del testo in un passaggio), nomi delle province invece degli identificativi nei testi letti dal giocatore, colonna sinistra con titoli e intestazioni a capo e assedio senza sottotitolo ripetuto. Fase 2.11 (27 novembre 2026, [PHASE_2_11_REPORT.md](docs/reports/gui/PHASE_2_11_REPORT.md)): sistema di revisione umana dei simboli araldici (classe documentaria e stato umano separati, fogli di contatto, nessun simbolo ancora approvato da una persona), stemma serbo convertito senza perdite dal GIF e varaha di Vijayanagara (129 Stati con simbolo), lettere vietnamite nell'atlante dei caratteri con ripiego su Source Sans 3 per IM FELL, modello del pannello della nazione a parti e rotte commerciali riusate (p95 dei fotogrammi di ricostruzione da 18–22 a 4–10 ms). Fase 2.12 (27 novembre 2026, [PHASE_2_12_REPORT.md](docs/reports/gui/PHASE_2_12_REPORT.md)): ricerca negli archivi (stemmario di Zurigo su e-codices, Grünenberg BSB Cgm 145, Met, Europeana; Library of Congress inaccessibile), prima immagine d'archivio nel registro (scudo d'Ungheria ritagliato da IIIF, pubblico dominio; 130 Stati con simbolo), schede complete e proposte dell'assistente separate dalle decisioni umane (ancora nessuna), barra superiore senza costruire le parti del pannello (p99 a pannello chiuso da 8,7 a 2,3 ms); la scheda Guerra resta limitata dalle interrogazioni della simulazione, non modificabili nella fase. Fase 2.12.1 (30 novembre 2026, [PHASE_2_12_1_REPORT.md](docs/reports/gui/PHASE_2_12_1_REPORT.md)): ogni bandiera dichiara il suo tipo d'insegna (stendardo del sovrano, insegna di battaglia, bandiera delle carte nautiche...; solo 14 nazioni hanno una bandiera vera e propria, 5 documentata), inventario per nazione con copertura storica, visiva e provvisoria separate, insegna provvisoria dichiarata (colore della mappa in cornice tratteggiata) in ogni punto dell'interfaccia per le 170 nazioni senza simbolo, licenze ricontrollate alla fonte, caso ungherese riaperto senza sostituzione, misura completa delle prestazioni e proposta per la simulazione (29 giri sulle province per costruzione della scheda Guerra). Fase 2.12.2 (30 novembre 2026, [PHASE_2_12_2_REPORT.md](docs/reports/gui/PHASE_2_12_2_REPORT.md)): audit visivo di tutte le immagini araldiche (qualità, coerenza, decisione per ognuna), origine dell'immagine nel registro (documento d'epoca, disegno moderno da fonti, originale), nove Stati europei con armi documentate (139 Stati con simbolo; sette disegni di Commons, due disegnati dal progetto da una blasonatura con scripts/heraldry/design.js, nessun generatore di immagini disponibile e nessun originale inventato), emblemi e sigilli su una piastrina chiara, galleria per aree; poi studio araldico in Figma ([PHASE_2_12_2_FIGMA_STUDIO.md](docs/reports/gui/PHASE_2_12_2_FIGMA_STUDIO.md): file «AETERNUM — HERALDRY STUDIO» con design system e direzioni conservate, Norvegia, Slesia e Austria interna disegnate con l'AI di Figma da blasonature documentate, 142 Stati con simbolo; fermato dal limite di chiamate MCP del piano Starter, licenza degli output da rivedere). Fase 2.13 (30 novembre 2026, [PHASE_2_13_REPORT.md](docs/reports/gui/PHASE_2_13_REPORT.md)): salvataggi, caricamento e scenari — formato 27 con integrità SHA-256, scrittura verificata e atomica con le cause dei guasti, scrittura su un altro thread da una copia della simulazione (15 ms sul gioco invece di 1 s), migrazione 26 → 27 in memoria, file problematici sempre elencati con la causa e mai cancellati, caricamento transazionale; menu con Continua e Scenari, pagina degli scenari con la mappa vera di ciascuno, pagine Salva (nome, conferma prima di sostituire) e Carica (ricerca, ordine, filtri, anteprime), F5/F9, salvataggio automatico a rotazione, campo di testo nei componenti; round trip con il motore completo. Riserve: schermata delle nazioni ancora sul vecchio disegno, 125% non è un passo della scala. Fase 2.14 (1 dicembre 2026, [PHASE_2_14_REPORT.md](docs/reports/gui/PHASE_2_14_REPORT.md)): rifinitura, accessibilità e audio — schermata delle nazioni sui componenti, campo di testo completo (cursore, selezione, appunti), «Riduci animazioni», hover e finestre con transizioni brevi, focus trattenuto nella finestra in cima e tasto che apre una domanda non più usato per risponderle, contrasto WCAG AA verificato da script, caricamento in due fasi con «Annulla», sistema audio (SDL3, mixer a quattro bus, 12 suoni sintetici del progetto, nessuna musica con licenza, gioco invariato senza dispositivo). Fase 2.15 (1 dicembre 2026, [PHASE_2_15_REPORT.md](docs/reports/gui/PHASE_2_15_REPORT.md)): direzione artistica e revisione anti-slop — audit globale con decisioni KEEP/REFINE/REPLACE/REBUILD, regole scritte (60/25/15, due caratteri, ornamento solo sulle finestre, scala dei disegni sulla carta), pannelli con un filo d'oro, città assediata in 3D solo da vicino, icona di «Continua», code dei suoni intere, catalogo dei riferimenti (Rijksmuseum, Met, principi di EU4 senza asset); Figma non scrivibile, specifica locale; completata con riserve. Intervento P1 (1 dicembre 2026, [PHASE_P1_REPORT.md](docs/reports/gui/PHASE_P1_REPORT.md)): leggibilità della mappa — la città assediata e il suo segno evitano i nomi (ridotta, spostata dentro la provincia o sostituita dal segno compatto), le formazioni degli eserciti evitano i nomi degli Stati (ridotte, spostate, raggruppate per Stato o mostrate come stendardo) e un gruppo si apre in un elenco nel pannello dell'esercito; solo disegno, simulazione invariata; completato con riserve. Priorità 2 (2 dicembre 2026, [PHASE_P2_REPORT.md](docs/reports/heraldry/PHASE_P2_REPORT.md)): identità visiva delle nazioni — audit e inventario delle 300 nazioni, controllo di tutte le assegnazioni (nessun errore dimostrato), 158 emblemi originali AETERNUM dichiarati non storici per le nazioni senza simbolo storico (forma dalla tradizione dei simboli, colore della mappa, geometria astratta), pagina di revisione umana offline; ogni nazione ha un emblema; revisione umana non ancora avvenuta, completata con riserve. P2-R (2 dicembre 2026, [PHASE_P2R_REPORT.md](docs/reports/heraldry/PHASE_P2R_REPORT.md)): il proprietario ha accettato tutti i 328 simboli per l'utilizzo nel gioco (170 storici, 158 originali), registrato come accettazione d'uso separata dalla revisione storica; nessun simbolo verificato storicamente, dubbi e avvertenze invariati, licenza degli originali ancora da decidere. Riserve: suoni sintetici e musica assente, lettori di schermo non supportati. Le altre schermate del gioco non sono ancora rifatte (fasi 2.13–2.15): i loro punteggi non cambiano finché non lo sono.

| Funzionalità | Peso | Stato | Punteggio | Prove |
|---|---:|---|---:|---|
| Interfaccia definitiva | 25 | parziale | 0,45 | stile da atlante, font IM FELL con accenti, schede; mappa a tutto schermo con barra degli indicatori reali, barra laterale, minimappa e pannello della nazione contestuale ([docs/interface.md](docs/interface.md), `test_hud.cpp`, sessione reale in `artifacts/ui-redesign/`); schermata di selezione con mappa, ricerca, filtri e tutte le 300 nazioni ([docs/start-screen.md](docs/start-screen.md), `test_start_screen.cpp`, sessione reale in `artifacts/start-screen/`); eserciti come miniature e province occupate tratteggiate (`docs/military.md`, `test_armies_occupation.cpp`); stima: molte schermate mancano |
| Opzioni, risoluzioni, scala dell'interfaccia | 10 | parziale | 0,5 | opzioni applicate subito e salvate fra le sessioni, scala dell'interfaccia 85–150% persistente, file danneggiato o non valido gestito (fase 2.3, `test_shell.cpp`, prove nel gioco in `artifacts/phase-2.3/`); menu, pagine e pausa verificati a 4 risoluzioni × 3 scale. Punteggio invariato: il resto dell'interfaccia di gioco (barre, pannelli) non è ancora rifatto né verificato a tutte le scale, e una frazione misurata non c'è ancora |
| Tutorial | 15 | assente | 0 | — |
| Localizzazione | 10 | assente | 0 | solo italiano |
| Prestazioni misurate su una partita lunga | 10 | assente | 0 | ultima misura della resa: Fase 2 |
| Pacchetto di rilascio | 15 | assente | 0 | — |
| Revisione umana completa di fonti, dati, stemmi e immagini | 15 | assente | 0 | `aeternum_validate --release`: 5 errori (fonti non approvate, compreso il Flags Repository) |

La CI su Windows e Linux è preparata in `.github/workflows/ci.yml` ma non è
mai stata eseguita: è conteggiata nella Fase 1.

Dipendenze: tutte le fasi precedenti.

---

## Prossimi passi

1. Primo commit, push e prima esecuzione della CI (in attesa di autorizzazione).
2. Fonti dei confini del 1444 con licenza verificata, poi l'Italia pilota
   ridisegnata e verificata da una persona.
3. Territorio per le 41 nazioni senza province.
4. Capitali e sovrani documentabili; cultura e religione per provincia.
5. Mappe tematiche, ricerca e tooltip. Interfaccia: se si sceglie l'alternativa B
   di `docs/rmlui-evaluation.md`, prima la CI verde con RmlUi e un solo motore di
   testo, poi la scheda dello Stato in RmlUi con le stesse azioni di quella nativa.
6. ~~Mantenimento militare ed eserciti~~: fondamenta fatte (Macrofase 4,
   `docs/military.md`, percorsi con Boost Graph Library 1.89.0;
   OpenVic-Simulation valutato e non integrato, voto 3/10). ~~Guerre,
   battaglie terrestri e occupazione~~: fase 4.4A. Prossimo: **assedi** (le
   capitali oggi non si occupano), poi punteggio di guerra e trattati di pace
   con cessioni; un'IA militare che confronti le forze prima di attaccare.
7. ~~Bilanciamento dell'economia iniziale~~: fatto nella fase 3.1 della
   Macrofase 3 (`docs/economy.md`). Dalla fase 4.4A anche l'IA recluta e paga
   eserciti; in 5 anni (`aeternum_sim run`) nessuno Stato va in debito o in
   disavanzo. Il bilanciamento dei costi militari non è stato studiato a
   fondo: l'accumulo di denaro dell'IA va rimisurato.
