# Metodologia storica di AETERNUM

Fase 5.1, 16 dicembre 2026. Stato: **bozza metodologica in attesa di revisione del proprietario**.

Questo documento fissa le regole con cui AETERNUM raccoglie, classifica, verifica e usa le informazioni storiche. Vale per ogni dato storico futuro e per la revisione di quelli esistenti. Non cambia nessun dato già nel gioco.

Documenti collegati:

- [HISTORICAL_SOURCES_REGISTER.md](HISTORICAL_SOURCES_REGISTER.md): il registro delle fonti e l'inventario preliminare per area;
- [HISTORICAL_PROVENANCE_SCHEMA.md](HISTORICAL_PROVENANCE_SCHEMA.md): lo schema tecnico, le regole di validazione e i codici d'errore;
- [HISTORICAL_DATA_LICENSES.md](HISTORICAL_DATA_LICENSES.md): licenze, consultazione, uso e incorporazione;
- [../data-sources-and-licensing.md](../data-sources-and-licensing.md): il sistema preesistente (registro, licenze, provenienza dei valori di gioco), che questa metodologia estende e non sostituisce;
- [../history.md](../history.md): il dataset storico del 1444 (Fase 2.5), che resta valido con i suoi limiti dichiarati.

---

## 1. Principi

1. **Nessuna invenzione presentata come storia.** Un nome, un sovrano, un confine, una data o una popolazione senza fonte non diventa mai un fatto. Se il gioco ne ha bisogno, è un'approssimazione o un contenuto originale, e lo dice.
2. **Fatto, ricostruzione e ipotesi restano distinti** (§2). L'etichetta non può mai dire più di quanto dicano le prove; il validatore lo impone (`research.presented_as_fact`).
3. **Nessun modello statale eurocentrico.** Lo Stato territoriale con confini lineari e sovranità esclusiva è una forma tra le altre, non la norma. Lo schema ammette confederazioni, autorità condivise, sistemi consuetudinari, comunità senza centro permanente, autorità religiose, popoli (§8.2).
4. **Ogni affermazione ha un tempo.** Data dell'evento, periodo di validità, data della fonte, data della ricostruzione e incertezza sono campi distinti (§5).
5. **La territorialità non è esclusiva per natura.** Influenza, tributo, uso stagionale, frequentazione, abitazione, condivisione e contesa coesistono sulla stessa area (§8).
6. **Le controversie si documentano, non si risolvono contando le fonti** (§7).
7. **I controlli automatici provano la completezza, non la verità.** La verità di un'affermazione è un giudizio umano registrato con autore, data e motivazione (§10).
8. **Le fonti scritte europee non hanno precedenza automatica.** Tradizione orale registrata, archeologia, linguistica storica, fonti in arabo, cinese, persiano, ge'ez, nahuatl, quechua e altre lingue pesano per la loro qualità, non per la loro origine (§3).

---

## 2. Natura dell'informazione: otto categorie

Ogni affermazione storica ha esattamente una categoria (`category` nello schema).

| Categoria | Significato | Esempio d'uso | Requisiti minimi |
|---|---|---|---|
| `documented` (Dato documentato) | affermato direttamente da una fonte | una data di incoronazione riportata da una cronaca coeva | fonti con localizzazione precisa |
| `reconstruction` (Ricostruzione storica) | ricostruito dagli storici combinando più prove | la sequenza dei sovrani di una dinastia con cronologie divergenti | fonti; alternative se esistono |
| `territorial_inference` (Inferenza territoriale) | estensione o relazione territoriale dedotta da prove indirette | area d'influenza ricavata da siti archeologici e tributi | `method` obbligatorio |
| `estimate` (Stima quantitativa) | numero ricostruito (popolazione, eserciti, gettito) | popolazione di una regione con forchetta | `method` obbligatorio |
| `hypothesis` (Ipotesi storiografica) | discussa, non dimostrata | un'origine dinastica proposta da un solo studio | confidenza al massimo `low` |
| `approximation` (Approssimazione tecnica) | semplificazione necessaria per rappresentare il dato nel gioco | un'area fluida assegnata a province discrete | `notes` obbligatorie |
| `original` (Contenuto originale AETERNUM) | scelta di progetto, non storia | un nome di gioco per un'entità senza nome attestato | `notes` obbligatorie |
| `unknown` (Informazione sconosciuta) | non si sa | il sovrano di un'area nel 1444 non è attestato | confidenza solo `insufficient` |

### 2.1 Corrispondenza con le categorie della Fase 4.5

La Fase 4.5 ha introdotto cinque categorie mostrate al giocatore (`DataOrigin` in `src/world/scenario.cpp`), derivate dal campo `kind` della provenienza dei valori di gioco (`data/provenance/`). Le otto categorie non le sostituiscono: le dettagliano a monte, nel livello di ricerca. Il collegamento è controllato (`research.link_kind`):

| `kind` del valore di gioco | Categoria 4.5 | Categorie di ricerca ammesse |
|---|---|---|
| `attested` | Dato documentato | `documented` |
| `interpretation` | Ricostruzione | `documented`, `reconstruction`, `territorial_inference`, `hypothesis` (quest'ultima solo con confidenza di gioco `low` o `insufficient`) |
| `estimate` | Approssimazione dichiarata | `estimate` |
| `design_choice` | Contenuto originale AETERNUM | `approximation`, `original` |
| `unknown` | Informazione sconosciuta | `unknown` |

Un valore di gioco può quindi mostrare *meno* di quanto la ricerca sappia (un fatto documentato usato come base di un'interpretazione), mai di più.

---

## 3. Classificazione delle fonti

### 3.1 Quattro classi

| Classe (`source_class`) | Comprende |
|---|---|
| `primary` | documenti coevi o quasi coevi, cronache, archivi amministrativi, iscrizioni, mappe storiche, trattati, corrispondenza, testimonianze dirette, testi religiosi o giuridici, **tradizioni orali registrate con metodo dichiarato** |
| `secondary` | monografie, studi accademici, articoli peer-reviewed, sintesi di storici specialisti, edizioni critiche, studi archeologici, linguistici, antropologici e di geografia storica |
| `institutional` | musei, archivi, biblioteche nazionali, università, istituti di ricerca, enti responsabili di patrimonio culturale |
| `support` | enciclopedie, atlanti divulgativi, dataset aperti, mappe generaliste, **Wikipedia e progetti collegati** |

Il tipo specifico (`source_type`) è una lista chiusa per classe (validatore: `source_type_fits`). Il sistema preesistente classificava già le fonti per *ruolo nel progetto* (`category`: geografia, storia, cultura…); la classe dice *che cosa è* la fonte, ed è un campo separato.

### 3.2 Uso di Wikipedia e delle fonti di supporto

Wikipedia è un punto di partenza per individuare la bibliografia, non una prova. Un'affermazione che si regge solo su una fonte `support` non può superare la confidenza `medium` senza una fonte primaria o secondaria (regola di revisione, §10; non è ancora un controllo automatico, vedi le riserve del rapporto 5.1). Il dataset del 1444 (Fase 2.5) cita 922 voci di Wikipedia in inglese: resta valido come primo strato, con il limite già dichiarato in [../history.md](../history.md).

### 3.3 Nessuna gerarchia rigida

Non esiste una scala fissa «primaria > secondaria > supporto». Una cronaca coeva può essere tendenziosa; una sintesi recente può incorporare archeologia che la cronaca ignorava; una tradizione orale registrata con metodo può essere l'unica testimonianza di un'organizzazione. Il revisore valuta ogni fonte per:

- vicinanza all'evento e posizione dell'autore;
- metodo dichiarato e possibilità di controllo;
- dipendenza da altre fonti (§7.2);
- aggiornamento rispetto alla ricerca successiva;
- lingua e tradizione: una fonte non è più affidabile perché scritta in una lingua europea o tradotta in inglese.

### 3.4 Edizioni

Si cita sempre l'edizione consultata (`edition`, `year`). Una fonte che ne sostituisce un'altra lo dichiara (`supersedes`); citare l'edizione superata produce un avviso (`research.older_edition`).

---

## 4. Registro delle fonti

Il registro macchina è uno solo: `data/sources/registry.json` (schema `aeternum-sources/1`). La Fase 5.1 lo ha esteso con campi bibliografici facoltativi, senza cambiare le voci esistenti. I dettagli sono in [HISTORICAL_SOURCES_REGISTER.md](HISTORICAL_SOURCES_REGISTER.md) §1.

Regole che il validatore applica:

- un identificativo stabile e unico per fonte;
- l'URL è obbligatorio solo per le fonti digitali (`medium: digital`); le fonti a stampa e d'archivio non ne hanno bisogno;
- una fonte d'archivio indica almeno l'istituzione (`archive.institution`), e quando le conosce fondo, serie, unità e segnatura;
- ISBN e DOI, se presenti, devono essere formalmente validi (cifra di controllo dell'ISBN, forma `10.xxxx/…` del DOI);
- le lingue sono codici BCP-47;
- `supersedes` e `depends_on` puntano a fonti esistenti.

Regola che nessun validatore può applicare e che resta un obbligo di chi scrive: **non inventare mai ISBN, DOI, date, pagine o URL.** Un campo che non si conosce resta vuoto.

---

## 5. Contesto temporale

Ogni affermazione ha un periodo (`period`) con:

| Campo | Significato |
|---|---|
| `event_date` | data di un singolo evento |
| `from`, `to` | periodo di validità dichiarato |
| `earliest`, `latest` | limiti più larghi ammessi dalle prove |
| `precision` | `day`, `month`, `year`, `decade`, `century`, `approximate`, `unknown` |
| `note` | come è stato stabilito il periodo |

La data della fonte è nel registro (`year`, `content_updated_at`); la data della ricostruzione e della revisione è nella storia dell'affermazione (`history[].at`). Le date sono ISO parziali (`1444`, `1444-11`, `1444-11-10`); le date prima dell'anno 1 non sono ancora supportate (riserva).

Un valore di gioco che cita un'affermazione storica deve avere la sua data di validità (`valid_from`) dentro i limiti del periodo dell'affermazione (`research.link_period`).

---

## 6. Confidenza

### 6.1 Scala

| Livello | Quando |
|---|---|
| `high` | fonti indipendenti e concordi; nessuna divergenza nota rilevante |
| `medium` | una fonte solida, o fonti con divergenze minori |
| `low` | fonti scarse, tarde, indirette o in disaccordo; ricostruzione plausibile |
| `insufficient` | le prove non bastano per affermare nulla |

Nessuna percentuale: una cifra suggerirebbe una precisione che la ricerca storica non ha.

### 6.2 Separata dalla categoria e per aspetto

Una ricostruzione può avere confidenza alta; un dato documentato da una sola fonte tendenziosa può averla bassa. Per questo la confidenza ha un valore complessivo (`overall`) e, quando servono, valori per aspetto:

- `existence`: l'entità esisteva;
- `location`: dove;
- `chronology`: quando;
- `authority_form`: che forma aveva l'autorità;
- `extent`: estensione territoriale.

Esempio: l'esistenza di un'organizzazione politica può essere `high` e la sua estensione `low`.

Vincoli: un'informazione `unknown` è al massimo `insufficient`; un'ipotesi è al massimo `low`; un'affermazione con confidenza `insufficient` non può essere verificata né approvata per l'integrazione (salvo che sia proprio un `unknown`).

---

## 7. Controversie

### 7.1 Procedura

Quando le fonti divergono, l'affermazione registra:

1. ogni interpretazione (`alternatives[]`), con le sue fonti, il metodo e le note;
2. le ragioni del disaccordo (`controversy.reasons`);
3. l'eventuale consenso prevalente (`controversy.consensus`), che è obbligatorio quando lo stato della controversia è `consensus`;
4. ciò che non si sa (`controversy.unknowns`);
5. le dipendenze bibliografiche tra le fonti (`controversy.dependencies`).

Un'affermazione `disputed` deve avere una controversia aperta (`research.bad_controversy`).

### 7.2 Regole

- **Mai risolvere contando le fonti.** Dieci sintesi che copiano la stessa cronaca valgono una testimonianza.
- **Fonti dipendenti non sono indipendenti.** Il registro dichiara le dipendenze (`depends_on`); il validatore avvisa quando una confidenza `high` poggia su più fonti che derivano tutte da una sola (`research.dependent_sources`).
- Il gioco può scegliere un'interpretazione per rappresentarla, ma la scelta è un `design_choice` o un'`interpretation` dichiarata, e le alternative restano nel livello di ricerca.

---

## 8. Metodologia territoriale

### 8.1 Relazioni

| Relazione (`territory.relation`) | Significato | Esclusiva per natura |
|---|---|---|
| `sovereignty` | territorio attribuito a un'autorità | può esserlo |
| `control` | effettivamente controllato | può esserlo |
| `dependency` | dipendente da un'autorità | può esserlo |
| `local_authority` | autorità locale sotto o accanto a un'altra | può esserlo |
| `influence` | influenza politica, religiosa o commerciale | no |
| `tributary` | rapporto tributario | no |
| `inhabited` | presenza di comunità | no |
| `frequented` | utilizzato o frequentato | no |
| `seasonal_use` | uso stagionale | no |
| `shared` | condiviso | no |
| `contested` | conteso | no |
| `undocumented` | non documentato | no |
| `jurisdiction` | autorità limitata a competenze dichiarate (`competences`); Fase 5.3 | no |
| `claimed` | sovranità o autorità rivendicata, non esercitata; Fase 5.3 | no |

Una relazione non esclusiva dichiarata esclusiva è un errore (`research.exclusive_relation`). La localizzazione (`precise`, `approximate`, `regional`, `unknown`) e il tipo di confine (`defined`, `fuzzy`, `unknown`) sono obbligatori; `overlaps` elenca le altre entità con relazioni sulla stessa area.

### 8.2 Forme di autorità

Il campo `kind` di un'entità storica non presuppone lo Stato: `centralized_state`, `kingdom`, `empire`, `city_state`, `confederation`, `regional_authority`, `chiefdom`, `customary_system`, `community_organization`, `decentralized_polity`, `shared_authority`, `community_without_permanent_center`, `people`, `religious_authority`, `other`.

Dalla Fase 5.3 la lista è esaminata in [AUTHORITY_FORMS.md](AUTHORITY_FORMS.md): `people` è una comunità culturale e non una forma di autorità; il tipo `political_organization` registra un'organizzazione di forma non documentata. Tipologie, dimensioni dell'autorità e relazioni tra organizzazioni sono descritte in [POLITICAL_ORGANIZATIONS_MODEL.md](POLITICAL_ORGANIZATIONS_MODEL.md).

L'entità storica è un oggetto di ricerca, non un Paese giocabile. Il passaggio da entità storica a rappresentazione nel gioco è una decisione separata (fasi successive).

### 8.3 Province tecniche

Le province del mondo di gioco sono una griglia tecnica, non unità storiche. Un'affermazione le cita con un grado di corrispondenza (`fit`: `exact`, `partial`, `approximate`, `uncertain`).

- Non si forza mai la corrispondenza: un'area con localizzazione `regional` o `unknown` non può dichiarare province `exact` (`research.forced_mapping`).
- Le province citate devono esistere nella campagna `world_1444` (`research.unknown_province`).
- Una provincia non appartiene a un'entità per il solo fatto di comparire in un'affermazione: compare con la relazione e la corrispondenza dichiarate.

---

## 9. Nomi ed endonimi

Ogni entità può avere più nomi (`names[]`), ciascuno con tipo, lingua (BCP-47), scrittura, periodo d'uso, fonti.

| Tipo | Significato |
|---|---|
| `endonym` | nome usato dalla comunità stessa |
| `exonym` | nome dato da altri |
| `contemporary_attestation` | forma attestata in fonti coeve |
| `historiographic` | nome usato dalla storiografia moderna |
| `transliteration` | traslitterazione o romanizzazione (il sistema va nelle note) |
| `variant` | variante |
| `game_convention` | nome adottato nel gioco per convenzione |

Regole:

- un nome non convenzionale ha una lingua; un nome convenzionale ha una motivazione (`rationale`);
- **nessuna etimologia inventata:** il campo `meaning` richiede una fonte (`research.invented_etymology`);
- l'endonimo non è automaticamente il nome di gioco, e l'esonimo europeo non è automaticamente quello «corretto»: la scelta del nome di gioco si motiva caso per caso;
- nomi che una comunità considera offensivi si registrano come attestazioni storiche, con nota, e non si usano come nome di gioco senza motivazione esplicita.

---

## 10. Stati di revisione

### 10.1 Stati

| Stato | Significato |
|---|---|
| `draft` (Bozza) | registrata, non ancora ricercata; avvisi al posto degli errori per fonti e periodo |
| `researching` (In ricerca) | fonti in raccolta |
| `documented` (Documentato) | solo categoria `documented`, verificato da una persona |
| `reconstruction_verified` (Ricostruzione verificata) | `reconstruction`, `territorial_inference` o `estimate`, verificata da una persona |
| `disputed` (In controversia) | controversia aperta documentata |
| `needs_revision` (Da revisionare) | da riaprire |
| `approved_for_integration` (Approvato per l'integrazione) | può alimentare un valore ufficiale del gioco |
| `rejected` (Rifiutato) | non usare; resta nello storico |
| `superseded` (Superato) | sostituito da un'altra affermazione (`superseded_by`); stato finale |

Le transizioni ammesse sono elencate in [HISTORICAL_PROVENANCE_SCHEMA.md](HISTORICAL_PROVENANCE_SCHEMA.md) §5. Le approssimazioni, i contenuti originali, le ipotesi e gli `unknown` passano da `researching` direttamente ad `approved_for_integration`, perché non c'è un fatto da verificare.

### 10.2 Revisione umana e revisione automatica

| Controllo automatico (validatore) | Giudizio umano |
|---|---|
| campi obbligatori, forme di ISBN, DOI, date e lingue | se la fonte dice davvero ciò che si afferma |
| esistenza delle fonti citate e delle province | qualità e indipendenza delle fonti |
| coerenza tra categoria, stato e confidenza | correttezza della categoria scelta |
| relazioni territoriali non forzate | esattezza della ricostruzione territoriale |
| storia coerente, nessuna sovrascrittura silenziosa | merito di una controversia |
| licenza verificata per il materiale incorporato | rispetto per le comunità rappresentate |

Gli stati `documented`, `reconstruction_verified`, `approved_for_integration` e `superseded` richiedono un revisore umano (`github:` o `person:`; `assistant:` e `script:` sono rifiutati, `research.not_human`).

### 10.3 Secondo revisore

Un'affermazione importante (`importance: major`: per esempio l'esistenza o la forma di un'organizzazione politica, un'assegnazione territoriale, un nome ufficiale di gioco) va approvata da una persona diversa dall'autore e da chi l'ha verificata (`research.not_independent`).

### 10.4 Storia e sovrascritture

Ogni cambiamento di stato è un evento con revisione numerata, autore, data e motivazione obbligatoria. Il confronto tra due versioni di un file (`compare_research_versions`) rifiuta:

- un'affermazione cancellata (si rifiuta o si supera, non si cancella);
- una storia riscritta;
- un contenuto cambiato senza nuova revisione (`research.silent_change`);
- un'entità cancellata.

Il confronto è disponibile come funzione e coperto dai test; non è ancora collegato a un controllo su git in CI (riserva del rapporto 5.1).

---

## 11. Licenze

Riassunto; le regole complete sono in [HISTORICAL_DATA_LICENSES.md](HISTORICAL_DATA_LICENSES.md).

- **Consultare** una fonte non richiede una licenza aperta.
- **Usare un fatto** ricavato da una fonte non è copiare: i fatti non sono protetti, la loro selezione e forma espressiva sì.
- **Incorporare materiale** (testo, geometrie, tabelle, immagini) richiede una licenza verificata compatibile (`research.unlicensed_material`).
- Una licenza sconosciuta equivale a nessuna autorizzazione per l'incorporazione.

---

## 12. Rispetto delle comunità

- Le informazioni su comunità indigene, sacre o sensibili si trattano con le indicazioni delle comunità stesse quando esistono (per esempio i principi CARE per i dati indigeni, i protocolli AIATSIS, le indicazioni di Native Land Digital sull'uso non legale delle sue mappe).
- Una mappa di territori indigeni non è una prova di confini storici del 1444 e non si usa come tale.
- Nessuna rappresentazione suggerisce che un'area fosse «vuota» perché non documentata in fonti europee: l'assenza di dati è `undocumented` o `unknown`, mai «terra di nessuno».

---

## 13. Che cosa questa fase non fa

La Fase 5.1 crea il metodo e l'infrastruttura. Non classifica le 1.217 province senza proprietario di `world_1444`, non aggiunge entità, comunità o assegnazioni territoriali, e non cambia nessun valore del gioco.
