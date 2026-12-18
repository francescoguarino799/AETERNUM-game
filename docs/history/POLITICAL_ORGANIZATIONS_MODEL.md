# Modello delle organizzazioni politiche e delle forme di autorità

Fase 5.3, 16 dicembre 2026. Questo documento descrive il modello concettuale. I campi e i controlli sono in [POLITICAL_ORGANIZATIONS_SCHEMA.md](POLITICAL_ORGANIZATIONS_SCHEMA.md); il catalogo delle forme di autorità e le dimensioni descrittive sono in [AUTHORITY_FORMS.md](AUTHORITY_FORMS.md). Il metodo generale (fonti, confidenza, revisione) resta quello di [HISTORICAL_METHODOLOGY.md](HISTORICAL_METHODOLOGY.md).

**Principio.** Lo Stato è una delle forme possibili di organizzazione politica, non il modello su cui costruire le altre. Il modello non contiene organizzazioni storiche: è una struttura capace di ospitarle quando saranno documentate. Che una struttura dati possa rappresentare qualcosa non prova che quella cosa sia esistita.

---

## 1. Concetti distinti

| Concetto | Nel modello | Che cosa non implica |
|---|---|---|
| **Organizzazione politica** | entità con un `kind` politico (tutti tranne `people` e `territory`) | confini, capitale, territorio continuo, sovrano, dinastia, esercito, fisco, riconoscimento, bandiera, amministrazione uniforme |
| **Forma di autorità** | affermazione `authority_form`, valori dal catalogo della 5.1 | una specifica organizzazione: la stessa forma può essere di molte, una organizzazione può averne più di una |
| **Struttura istituzionale** | affermazioni `institution` (organo o carica) e `decision_making` | una costituzione di tipo moderno |
| **Comunità culturale o sociale** | entità `people` | nessuna autorità politica: un popolo non diventa un regno, una lingua non diventa una nazione, una religione non diventa una teocrazia |
| **Autorità territoriale** | affermazione `territorial_relation` con una delle 14 relazioni | possesso esclusivo |
| **Controllo effettivo** | relazione territoriale `control` | rivendicazione (`claimed`), legittimità (`sovereignty`), influenza (`influence`), subordinazione formale (`dependency`, `tributary`), autorità religiosa o commerciale (`jurisdiction`) |
| **Stato** | valore `state` del tipo organizzativo, accanto agli altri | che l'organizzazione sia giocabile, dichiari guerra o possieda province: sono decisioni del modello di gioco (§10) |

Il validatore impone la separazione tra comunità e organizzazione (`organization.not_political`). Un'entità `people` non può avere caratteristiche politiche, relazioni politiche o relazioni territoriali di autorità (`sovereignty`, `control`, `dependency`, `tributary`, `local_authority`, `jurisdiction`, `claimed`). Può essere solo oggetto di una relazione `authority_over`: un'organizzazione esercita autorità su una comunità.

## 2. Un'organizzazione è un insieme di affermazioni

Un'organizzazione è un'entità del livello di ricerca (`aeternum-research/1`). Tutto ciò che se ne sa è un'affermazione distinta:

```
entità (identità stabile: id, nomi, tipo generale)
  ├─ esistenza            affermazione existence, con il suo periodo
  ├─ tipo organizzativo   affermazione organization_type
  ├─ forme di autorità    affermazione authority_form
  ├─ legittimità, distribuzione del potere, decisioni, successione,
  │  competenze, mobilitazione: un'affermazione per dimensione
  ├─ istituzioni          affermazione institution per organo o carica
  ├─ relazioni            political_relation e continuity, con un oggetto
  └─ territorio           territorial_relation, con relazione e competenze
```

Ogni affermazione ha fonti, riferimento preciso, periodo, confidenza per aspetto, revisione e storia propri. Un'organizzazione può quindi avere l'esistenza documentata, la successione incerta, le istituzioni ricostruite e l'estensione controversa, senza un'unica confidenza che nasconda le differenze.

**Nessun campo è obbligatorio oltre all'identità.** Capitale, sovrano, dinastia, confini e popolazione sono affermazioni facoltative. Un'organizzazione di cui si conosce solo l'esistenza è un'entità `political_organization` con un'unica affermazione `existence`.

## 3. Tipologie organizzative

Il tipo organizzativo (`organization_type`) dice che genere di organizzazione è. Le forme di autorità dicono come si esercita il potere. La forma di governo, per esempio la monarchia, è una combinazione di legittimità, successione e modalità decisionali, non un tipo.

| Valore | Tipologia (brief §4) | Nota |
|---|---|---|
| `state` | A, Stati e organizzazioni territoriali centralizzate | è una tipologia fra le altre |
| `dynastic_realm` | B, regni e domini dinastici | la dinastia non è obbligatoria per i sistemi monarchici |
| `empire_or_supraregional` | C, imperi e sistemi sovraregionali | non implica un'amministrazione diretta e uniforme |
| `confederation` | D, confederazioni | autonomia delle parti, competenze comuni limitate |
| `federation_or_union` | E, federazioni e unioni | nessun modello costituzionale moderno imposto |
| `autonomous_city` | F, città autonome e città-Stato | il territorio oltre il nucleo urbano è facoltativo |
| `local_or_community` | G, organizzazioni locali e comunitarie | senza gerarchia territoriale |
| `religious` | H, autorità religiose | l'autorità religiosa non è automaticamente una teocrazia |
| `commercial` | I, organizzazioni commerciali | solo con una funzione di autorità documentata |
| `other` | L, altre | per non forzare configurazioni impreviste |

- Più tipi insieme sono ammessi, per esempio `dynastic_realm` e `religious`.
- Non esiste una gerarchia obbligatoria tra i tipi.
- I nuovi tipi si aggiungono in coda e gli id esistenti non cambiano.

## 4. Autorità multiple e sistemi policentrici

Il modello non ha un campo «proprietario».

- **Più autorità sullo stesso territorio.** Più affermazioni sulla stessa provincia, ciascuna con la sua relazione:
  - `jurisdiction` limitata a competenze (giustizia, religione, commercio…);
  - `control`;
  - `local_authority`;
  - `shared`.
  `overlaps` collega le entità presenti sulla stessa area. Le relazioni non esclusive non possono essere dichiarate esclusive (`research.exclusive_relation`).
- **Più autorità sulla stessa popolazione.** Più relazioni `authority_over` verso la stessa entità `people`, ognuna con le sue `competences`: per esempio fiscalità a un'organizzazione e religione a un'altra.
- **Subordinazione parziale.** Una relazione `subordination`, `vassalage` o `tributary` con `degree: partial` e le competenze cedute, accanto a una relazione `autonomy` con le competenze conservate.
- **Formale ed effettivo.** Ogni relazione politica dichiara `nature`:
  - `formal`;
  - `effective`;
  - `claimed`;
  - `nominal`;
  - `unknown`.
  La sovranità formale di un'organizzazione e il controllo militare di un'altra sono due affermazioni distinte.
- **Autorità contestate o temporanee.** Periodo della singola affermazione, `contested`, controversia aperta.

## 5. Relazioni tra organizzazioni

Le relazioni politiche (`political_relation`) e quelle di continuità (`continuity`) sono affermazioni con un oggetto:

- **politiche:** `alliance`, `subordination`, `dependency`, `vassalage`, `tributary`, `protection`, `confederation_member`, `federation_member`, `membership`, `association`, `rivalry`, `conflict`, `recognition`, `coordination`, `delegated_authority`, `autonomy`, `personal_union`, `authority_over`;
- **di continuità:** `succeeded_by`, `split_into`, `merged_into`, `separated_from`, `dissolved` e `inactive` (gli ultimi due senza oggetto).

Le parole dell'elenco non equivalgono alle categorie giuridiche delle fonti. Quando una fonte usa una categoria propria, la si riporta in `summary` e `notes`, e la relazione del modello è la traduzione più vicina, con la confidenza che merita.

Ogni relazione ha un periodo, una natura, un grado facoltativo, delle competenze, fonti, confidenza, stato e controversie. Le relazioni non si deducono mai da nomi, culture condivise o vicinanza: il modello non ha alcuna regola che le generi.

## 6. Territorio, popolazione, giurisdizione

Le 12 relazioni territoriali della 5.1 restano invariate (stessi id, stesso significato). Ne sono state aggiunte due, perché il brief chiede di distinguere concetti che le 12 non separavano:

- `jurisdiction`: autorità limitata a competenze dichiarate (`competences` obbligatorie). Una giurisdizione religiosa, commerciale o giudiziaria non è un possesso territoriale.
- `claimed`: sovranità o autorità rivendicata e non esercitata. Prima l'unica via era `sovereignty`, che confondeva attribuzione e rivendicazione.

Sono aggiunti anche due campi facoltativi:

- `competences`: che cosa copre la relazione;
- `discontinuous`: controllo intermittente o a macchie.

| Concetto (brief §8) | Rappresentazione |
|---|---|
| presenza di una popolazione | `inhabited`, `frequented`, `seasonal_use` di un'entità `people` |
| presenza di un'organizzazione | `local_authority`, `shared` o `influence` |
| autorità esercitata | `local_authority`, `control` |
| giurisdizione su materie | `jurisdiction` con `competences` |
| controllo effettivo | `control` (eventualmente `discontinuous`) |
| sovranità o legittimità rivendicata | `claimed`; `sovereignty` per un'attribuzione documentata |
| appartenenza a una rete o struttura | relazione politica `membership`, `confederation_member`, `federation_member` |
| influenza indiretta | `influence` |
| subordinazione territoriale | `dependency`, `tributary` |
| territori condivisi, autorità sovrapposte | `shared`, `overlaps`, più affermazioni sulla stessa provincia |
| controllo discontinuo | `control` con `discontinuous: true` |

**Province aggregate (`_99`).** Un'affermazione cita una provincia con un grado di corrispondenza (`fit: partial`). Più affermazioni di organizzazioni diverse possono citare la stessa provincia aggregata, senza che le sue componenti condividano un'organizzazione.

## 7. Tempo e trasformazioni

- Ogni affermazione ha un periodo con precisione dichiarata e, se serve, limiti `earliest`/`latest`. Le date incerte sono intervalli, mai precisioni inventate.
- La confidenza cronologica (`confidence.chronology`) è separata da quella sull'esistenza (`confidence.existence`) e sulla forma (`confidence.authority_form`).
- **Identità e trasformazione.** L'identità è l'entità. Una trasformazione istituzionale è una nuova affermazione con un periodo successivo: per esempio `decision_making: council` fino al 1430 e `assembly` dal 1431. Le affermazioni precedenti non si riscrivono.
- **Cambio di nome.** È un nuovo nome con un proprio periodo nella stessa entità, quindi non crea una nuova organizzazione.
- **Successione politica.** Non implica continuità d'identità. Quando le fonti indicano una nuova entità, si crea un'entità distinta, collegata da `succeeded_by`.
- **Scissioni e fusioni.** `split_into` e `merged_into` collegano entità che restano tutte nel registro. Nessuna entità si cancella: un'affermazione superata diventa `superseded` e una cancellazione è un errore (`research.claim_deleted`, `research.entity_deleted`).
- **Periodi di inattività:** `inactive`, con periodo. **Dissoluzione:** `dissolved`, con data.
- Nessuna genealogia politica è generata automaticamente.

## 8. Provenienza e revisione

Vale la catena della 5.1:

**organizzazione o relazione → affermazione → fonte → riferimento preciso → confidenza → revisione**

- Le affermazioni importanti richiedono un secondo revisore indipendente (`research.not_independent`).
- L'assistente e gli script non approvano (`research.not_human`).
- Una validazione tecnica, cioè 0 errori del validatore, non equivale a una validazione storica: lo dice lo stato di revisione, che solo una persona sposta.
- Wikipedia non basta per una classificazione complessa. Le fonti candidate con licenza incerta non si importano come dati (`research.unlicensed_material`).

## 9. Ricerca, mondo di gioco, simulazione

| Livello | Dove | Fase 5.3 |
|---|---|---|
| **A. Ricerca storica** | `data/history/research/*.json`, `src/sources/research.*` | implementato: tipi, dimensioni, relazioni, giurisdizioni, validazione, test |
| **B. Mondo di gioco** | `data/history/1444/entities.json` (304 entità, `entity_type` in 33 valori, `government_form` in testo libero), `relations.json` (14 tipi) | non modificato |
| **C. Simulazione** | `src/sim/` (Stati per tag, governi, successioni) | non modificata |

Il passaggio dalla ricerca al gioco resta quello della 5.1: un valore di gioco cita le affermazioni su cui si regge (campo `research` della provenienza). I contenuti ufficiali possono citare solo affermazioni approvate.

Il modello di gioco dovrà decidere, per ogni organizzazione validata, che cosa può fare: essere selezionata, possedere province, fare diplomazia, dichiarare guerra. **Proposta per le fasi successive, da decidere:**

- giocabili solo le organizzazioni con un tipo territoriale (`state`, `dynastic_realm`, `empire_or_supraregional`, `autonomous_city`) e un controllo effettivo documentato;
- le altre presenti come attori non giocabili: autorità religiose, reti commerciali, comunità.

Corrispondenza indicativa tra gli `entity_type` del gioco e i tipi organizzativi (nessuna conversione automatica):

| `entity_type` del gioco | Tipo organizzativo più vicino |
|---|---|
| kingdom, duchy, grand_duchy, principality, grand_principality, county, marquisate, landgraviate, electorate, march, lordship, despotate, emirate, sultanate, beylik, khanate | `dynastic_realm` o `state`, da documentare caso per caso |
| empire, shogunate, alliance_empire | `empire_or_supraregional` |
| republic | `state` o `autonomous_city` |
| city_state | `autonomous_city` |
| confederation, league, tribal_confederation | `confederation` |
| personal_union | relazione `personal_union`, non tipo |
| theocracy, prince_bishopric, military_order | `religious`, più un tipo territoriale se documentato |
| merchant_company | `commercial` |
| chiefdom | `local_or_community` o forma `chiefdom` |
| co_principality | relazione `shared` più `state` |
| colony, military_lordship | `other` fino a documentazione |

## 10. Limiti del modello

- **Vocabolari chiusi.** Una forma imprevista va in `other` con le note, finché non si aggiunge un valore. Aggiungere un valore è una modifica del codice, documentata e testata.
- **Gradi di subordinazione su 4 livelli** (`full`, `partial`, `nominal`, `unknown`): non è una misura quantitativa.
- **Nessun controllo di coerenza temporale tra relazioni.** Per esempio una fusione datata prima della nascita dell'organizzazione non viene segnalata. Il controllo è rinviato.
- **Successione d'identità registrata solo in avanti** (`succeeded_by`, `split_into`, `merged_into`). La relazione inversa si ricava, non si dichiara due volte.
- **Popolazione distribuita in più province.** Si rappresenta con l'entità `people` e le sue relazioni `inhabited`. L'autorità su di essa (`authority_over`) non ha una geografia propria: se serve, si aggiunge una relazione territoriale dell'organizzazione.
