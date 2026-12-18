# Fase 4.8 — Identità della campagna — Rapporto

Data: 15 dicembre 2026. Stato: **completata con riserve**, in attesa della revisione del proprietario. La 4.9 non è
iniziata.

## A. Obiettivo

Dare a ogni partita un'identità stabile: un id unico che non deriva da scenario, seme o nome della nazione e che
sopravvive a salvataggi manuali, salvataggi automatici, caricamenti, rinomina e a qualunque cambiamento politico dello
Stato giocato. L'identità resta separata da salvataggio, scenario, nazione iniziale e Stato corrente. Formato 36
invariato, determinismo e checksum invariati.

## B. Audit

Prima della 4.8 nel codice non esisteva alcuna identità della campagna.

- `sim::SaveMeta` descrive il singolo file: nome, data, giocatore, scenario, impronta d'integrità.
- Il flusso dei salvataggi automatici (`autosave_stream_`, 4.4) vive solo nei nomi dei file e cambia quando si
  riprende da un salvataggio manuale, quindi non può fare da identità.
- La selezione della 4.7 (`game::CountrySelection`) conserva scenario, versione, impronta e nazione solo fino
  all'avvio.
- Il tag del giocatore si imposta solo all'avvio e non cambia, ma il nome dello Stato e il suo territorio possono
  cambiare. Il tag inoltre non è unico tra partite diverse.

Conclusione: il posto giusto è `meta`, che è descrittivo, sta fuori dallo stato simulato e dalla checksum ed è coperto
dal sigillo d'integrità (SHA-256 del contenuto, formato ≥27). Nessun secondo sistema di salvataggio o catalogo.

## C. Architettura precedente

- Salvataggio: `meta` + `state`, con `meta.integrity` = digest del contenuto.
- `open_save` esegue nell'ordine: controllo d'integrità → `migrate` (registro della 4.2) → `meta_from`.
- Elenco e scheda dei salvataggi (4.3), flussi e recupero dei salvataggi automatici (4.4), catalogo degli scenari
  (4.5/4.6), selezione e avvio (4.7).
- L'interfaccia mostrava «Partita in corso» con il nome dello Stato e nient'altro.

## D. Nuovo modello

In `src/sim/save.hpp`:

```
CampaignIdentity { version, id, name, created_at, origin, origin_complete, status, note }
CampaignOrigin   { scenario, scenario_version, scenario_sha256, start_date, nation, nation_name, seed }
CampaignStatus   { Complete, Legacy, Damaged, Inconsistent }
```

- **id**: 32 cifre esadecimali (128 bit), generato da `game::new_campaign_id()` con `std::random_device` più orologio,
  mescolati con splitmix. La casualità resta fuori dalla simulazione: l'id non entra nello stato, nel seme né nella
  checksum.
- **Logica non grafica** in `src/game/campaign_identity.*`:
  - creazione;
  - nome predefinito, per esempio «Repubblica di Venezia — Campagna del 1492»;
  - controllo e rinomina del nome;
  - nome unico «(2)», «(3)» quando un'altra campagna porta già lo stesso nome;
  - etichette di stato;
  - raggruppamento dei salvataggi per campagna, con rilevamento dei conflitti.
- **Informazioni correnti** (data, Stato corrente, numero di salvataggi): non sono memorizzate due volte. Vengono dallo
  stato e dall'elenco dei salvataggi quando servono.

## E. Separazione campagna / salvataggio / scenario

| Concetto | Dove | Identificatore |
|---|---|---|
| Campagna | `meta.campaign` | `campaign.id` (casuale, stabile) |
| Salvataggio | il file | `meta.integrity` (SHA-256 del contenuto); il nome del file è solo un nome |
| Scenario | `data/campaigns/<id>/scenario.json` | id del manifesto + versione + impronta, copiati nell'origine |

- Più salvataggi, manuali e automatici, condividono lo stesso `campaign.id`.
- Una nuova partita riceve sempre un id nuovo, anche se scenario, nazione e seme sono gli stessi.
- Il nome della campagna non si usa mai come percorso.

## F. Nazione iniziale e Stato corrente

- **Nazione iniziale**: tag e nome all'avvio, salvati nell'origine e mai riscritti.
- **Stato corrente**: letto dallo stato simulato. Può cambiare nome, regime, dinastia o territorio, unirsi, frammentarsi,
  essere annesso, restaurato o cessare di esistere.
- I test P48_13–P48_24 modificano direttamente lo stato simulato in ognuno di questi modi, salvano e ricaricano:
  l'id, il nome e l'origine restano gli stessi.
- L'interfaccia mostra entrambi: «Nazione iniziale» e «Stato corrente».

## G. Persistenza e compatibilità

- Il blocco `meta.campaign` si scrive solo quando l'id non è vuoto.
- I lettori precedenti ignorano la chiave in più. I lettori nuovi applicano `resolve_campaign` subito dopo la
  migrazione.
- **File senza blocco (legacy)**:
  - **id**: `sha256("aeternum-legacy-campaign:" + digest)`, troncato a 32 caratteri, dove digest è `meta.integrity`
    (formato ≥27) o il digest del contenuto calcolato al volo (formati più vecchi). Lo stesso file dà quindi sempre lo
    stesso id.
  - **Dati ricavati dal file**: scenario, data iniziale, tag e seme.
  - **Dati lasciati vuoti**: nome all'avvio, versione e impronta dello scenario, data di creazione. Non vengono
    inventati.
  - **Stato**: `Legacy`.
- Un file legacy salvato di nuovo scrive il blocco con lo stesso id e resta `Legacy` (`origin_complete=false`).
- **Blocco danneggiato** (forma errata o id non valido) → `Damaged`, con id derivato come per i file legacy.
- **Origine incoerente** (scenario o data iniziale diversi da quelli del salvataggio) → `Inconsistent`, con l'id
  conservato.

## H. Modifiche al formato

Nessun cambio di numero: il formato resta **36**. Si aggiunge una chiave opzionale in `meta`. `docs/simulation.md` è
aggiornato con un paragrafo sul blocco.

## I. Migrazioni

Il registro della 4.2 non cambia. La risoluzione dell'identità avviene dopo la migrazione, ed è prudente: non
inventa dati, dà un id stabile e non riscrive i file su disco.

Il test di matrice `EveryFormatFromOneTo36…` (in `tests/test_save_compatibility.cpp`) verifica per ogni formato, da 1
a 36:

- stato `Legacy` e id valido;
- stesso id tra `load` e `read_save_info`;
- nessun nome, impronta o data di creazione inventati.

## J. Interfaccia

Nessuna schermata nuova: tutto si integra nelle pagine della 4.3, con il sistema grafico esistente (Source Sans 3 /
IM FELL English, palette della fase).

- **Pagina Salva**: nome della campagna in IM FELL color oro, campo di testo con il pulsante «Rinomina», riga
  d'origine («iniziata il … con … · scenario · ora: Stato, data · N salvataggi») e riga di nota (esito della rinomina
  o stato della campagna, se non completa).
- **Salvataggi esistenti / elenco Carica**: «Questa campagna · Stato» oppure il nome più recente della campagna più lo
  Stato, se il nome non lo contiene già.
- **Scheda di caricamento**, righe nuove:
  - Campagna, con «(nome provvisorio)» per i file legacy;
  - Stato della campagna;
  - Salvataggi collegati, con l'avviso di conflitto e l'indicazione «è la campagna in corso»;
  - Nazione iniziale («TAG (nome all'avvio non noto)» se manca);
  - Scenario d'origine (con «versione non nota» se manca);
  - Creata il;
  - «Nazione» è diventata «Stato corrente».
- **Dialogo di recupero**: si apre con «Campagna: …».
- **Ricerca nell'elenco**: trova anche il nome della campagna.
- **Rinomina**:
  - toglie gli spazi ai bordi;
  - rifiuta il nome vuoto, l'UTF-8 non valido, più di 80 caratteri, i caratteri di controllo e U+2028/2029;
  - accetta Unicode e caratteri come `/`, perché il nome resta solo testo.

## K. Test aggiunti e risultati

- `tests/test_campaign_identity.cpp`: `Campaign48.P48_01`–`P48_37` più `Campaign48.Benchmark`.
  - I test 1–35 coprono identità, origine, salvataggi e autosalvataggi, cambiamenti politici, compatibilità e
    sicurezza.
  - Alcuni numeri del capitolato sono coperti da test combinati e rimandano esplicitamente a quelli: 09–12, 16, 28,
    29 e 35.
  - Test in più: P48_36 (determinismo e checksum con e senza identità) e P48_37 (nome mostrato, riga, nome unico,
    nome più recente).
  - Tutto avviene in cartelle temporanee.
- `tests/test_save_compatibility.cpp`: asserzioni sull'identità aggiunte al test di matrice.
- **Test 35** (un caricamento fallito lascia intatta la partita in corso) è verificato a livello logico: il
  caricamento fallisce prima di toccare l'identità. Non è stato provato nel gioco.

## L. Test CI e Release

Esecuzione finale sequenziale con `artifacts/phase-4.8/scripts/final48.sh`, 15 dicembre 2026:

| Passo | Inizio | Fine | Esito |
|---|---|---|---|
| Build CI pulita (`-Werror`) | 10:23:33 | 10:30:43 | 0 |
| Suite CI | 10:30:43 | 10:55:54 | **1921 superati, 18 saltati, 0 falliti** |
| Build Release pulita | 10:55:54 | 11:02:23 | 0 |
| Suite Release | 11:02:23 | 11:27:08 | **1921 superati, 18 saltati, 0 falliti** |
| Benchmark | 11:27:08 | 11:27:09 | 0 |
| Checksum A/B | 11:27:09 | 11:27:20 | uguali alla 4.7 |

Totale: 1939 test, cioè i 1901 della 4.7 più 38 nuovi. I 18 saltati sono i benchmark e le prove opzionali,
`Campaign48.Benchmark` compreso. I log sono in `artifacts/phase-4.8/logs/`.

## M. Prove nel gioco e schermate ispezionate

Lo script `artifacts/phase-4.8/scripts/s48_identity.txt` usa eventi reali di mouse e tastiera (`ui click`, `ui type`,
`ui key`) e gira sulla build CI con `--saves` in una cartella temporanea.

Percorso:

1. catalogo → `italia_1492` → Venezia → gioca;
2. tre salvataggi manuali, più salvataggi automatici mensili;
3. rinomina in «Serenissima d'Oltremare»;
4. caricamento di salvataggi manuali e automatici, controllando che l'id resti lo stesso;
5. caricamento di un salvataggio del formato 26 riconosciuto come legacy;
6. seconda partita con lo stesso avvio, che riceve un id nuovo e il nome «… (2)».

| Risoluzione | Uscita | Controlli falliti nello script |
|---|---|---|
| 1920×1080 | 0 | 0 |
| 1600×900 | 0 | 0 |
| 1366×768 | 0 | 0 |
| 1280×720 | 0 | 0 |

Sono state prodotte 20 schermate (5 per risoluzione) in `artifacts/phase-4.8/screens`. Ho aperto e guardato davvero
queste:

- **1920×1080**: `save_page`, `renamed`, `load_card`, `load_list` (versione finale); `legacy_card` (prima delle
  correzioni alle etichette).
- **1600×900**: `legacy_card` (finale); `load_list` (intermedia).
- **1366×768**: `save_page` (finale); `load_list` (intermedia).
- **1280×720**: `renamed` e `legacy_card` (intermedie).

Le altre schermate sono state generate ma non riaperte dopo l'ultima esecuzione.

Correzioni nate dall'ispezione:

- etichetta troncata, diventata «Salvataggi collegati»;
- stato legacy ridondante;
- «Campagna iniziata il» diventata «Creata il»;
- nome dello Stato ripetuto nelle righe;
- due campagne con lo stesso nome;
- salvataggi vecchi che mostravano il nome precedente alla rinomina;
- «(nome provvisorio)» per i file legacy.

La prova manuale del proprietario è rimandata, come da capitolato. Nessun processo del gioco è rimasto aperto.

## N. Prestazioni

Mediana di 5 esecuzioni, build Release, salvataggio di `world_1444` (`artifacts/phase-4.8/bench_p48.json`):

| Misura | Con identità | Senza |
|---|---|---|
| Creazione dell'identità | 0,57 µs | — |
| Raggruppamento di 500 salvataggi | 118 µs | — |
| Lettura dei soli metadati | 12,3 ms | 12,8 ms |
| Caricamento completo | 30,7 ms | 31,8 ms |
| Scrittura (anche salvataggio automatico) | 32,6 ms | 32,0 ms |
| Dimensione del file | 584 675 B | 584 237 B (+438 B) |

Le differenze stanno dentro il rumore della misura. L'impatto sul salvataggio automatico è misurato come scrittura
con e senza il blocco, perché usa lo stesso percorso.

## O. Integrità e determinismo

- L'identità sta fuori da `state` e quindi fuori dalla checksum. Nessun dato simulato è stato escluso dalla checksum.
- Il sigillo d'integrità copre anche `meta.campaign`: un blocco modificato a mano senza ricalcolare il sigillo fa
  rifiutare il file come prima.
- Checksum CLI di `world_1444` e `demo_1444` a 0, 1, 30 e 365 giorni identiche alla 4.7 (per esempio
  `d78e97f8dc4c033c` e `eef664286291dbe4` a 365 giorni).
- Andata e ritorno di `italia_1492`: `034e64b2c053c676` sia nell'esecuzione sia nel riferimento.
- P48_36: stessa checksum con e senza identità, e tra due partite con id diversi.

## P. Riserve aperte

**Della 4.8:**

1. La rinomina si scrive su disco solo al salvataggio successivo.
2. Il nome di un file legacy si ricava dallo Stato corrente al momento del caricamento; diventa definitivo solo
   quando il file viene salvato di nuovo.
3. L'unicità del nome è controllata solo sui salvataggi presenti nell'elenco corrente.
4. Non esiste la ramificazione: caricare due volte lo stesso salvataggio e salvare da entrambe le sessioni produce due
   linee con lo stesso id. È così per scelta del capitolato (niente ramificazioni né cloni); l'interfaccia segnala solo
   i conflitti evidenti (data di creazione, scenario, data iniziale o nazione diversi).
5. Gli stati `Damaged` e `Inconsistent` vengono riscritti così come sono al salvataggio successivo; non c'è uno
   strumento di riparazione.
6. L'id del salvataggio è l'impronta d'integrità già esistente, non un campo nuovo.
7. Il test 35 è verificato a livello logico, non nel gioco.
8. Le prove nel gioco hanno usato la build CI, non la Release.
9. Prova manuale del proprietario non fatta.

**Dalle fasi precedenti, ancora aperte e non toccate:**

- **4.1–4.3**: restano quelle elencate nei rispettivi rapporti.
- **4.4**: collegamento simbolico non provato; ribellione provata solo come condizione preparata; circa 13 s di
  verifica per 20 file grandi.
- **4.5**: eserciti e tesori espliciti provati solo con fixture; testi che dicono «1444»; laboratorio ed esportatore
  sulla sequenza precedente.
- **4.6**: scenario regionale e non mondiale; dati non rivisti da una persona; nessuna data al 1618, 1648, 1700 o
  1815.
- **4.7**: prova manuale non fatta; flotte e dinastie assenti dallo schema; nomi moderni sopra le aree grigie.

## Q. File modificati

- **`src/sim/save.hpp`, `src/sim/save.cpp`**: modifica alla simulazione, motivata. Riguarda solo la serializzazione
  dei metadati e la risoluzione dell'identità alla lettura; nessuna regola di gioco.
- **`src/game/campaign_identity.hpp`, `src/game/campaign_identity.cpp`**: nuovi, 246 righe.
- **`src/game/save_catalog.hpp`, `src/game/save_catalog.cpp`**: `decode_utf8` reso pubblico; la ricerca trova anche
  il nome della campagna.
- **Interfaccia e app**: `src/app/application.hpp`, `src/app/application.cpp`, `src/app/menu_ui.cpp`,
  `src/app/save_ui.cpp`, `src/app/editor_mode.cpp` (comando di script `campaign`).
- **CMake**: `src/CMakeLists.txt`, `tests/CMakeLists.txt`.
- **Test**: `tests/test_campaign_identity.cpp` (nuovo, 711 righe), `tests/test_save_compatibility.cpp`.
- **Documentazione**: `docs/simulation.md`, `ROADMAP.md` (voce 4.8), questo rapporto.
- **Prove**: `artifacts/phase-4.8/` (script, log, schermate, benchmark).

Nessuna nuova dipendenza. Nessun commit, push o cambio di branch. Nessun salvataggio personale toccato.

## R. Rischi residui

- Due sessioni dello stesso salvataggio che salvano entrambe creano storie diverse sotto lo stesso id: è il limite
  della riserva 4.
- `random_device` su piattaforme esotiche potrebbe essere deterministico. L'orologio mescolato all'id riduce il
  rischio, ma non lo elimina in teoria.
- Un file legacy modificato a mano e sigillato di nuovo riceve un id diverso. È corretto, perché è un altro contenuto,
  ma un giocatore potrebbe non aspettarselo.

## S. Giudizio finale

L'identità della campagna funziona ed è separata da salvataggio, scenario, nazione iniziale e Stato corrente. Il
formato resta 36, le checksum non cambiano, tutti i 1939 test passano in CI e in Release, e le prove nel gioco sono
pulite a quattro risoluzioni. **Completata con riserve** (sezione P), in attesa di revisione. La Priorità 3 non viene
dichiarata completa; la 4.9 non è iniziata.
