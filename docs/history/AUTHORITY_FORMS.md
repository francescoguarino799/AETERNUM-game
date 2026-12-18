# Catalogo delle forme di autorità

Fase 5.3, 16 dicembre 2026. Questo documento esamina le 15 forme della Fase 5.1, cioè i valori di `kind` delle entità storiche ([HISTORICAL_METHODOLOGY.md](HISTORICAL_METHODOLOGY.md) §8.2), e le dimensioni descrittive aggiunte. Il modello concettuale è in [POLITICAL_ORGANIZATIONS_MODEL.md](POLITICAL_ORGANIZATIONS_MODEL.md).

Gli esempi sono **astratti**. Nessun esempio storico è usato come prova del funzionamento di una categoria.

---

## 1. Esito della revisione

| | Numero | Quali |
|---|---:|---|
| Forme originarie mantenute con lo stesso id | 15 | tutte: nessun dato esistente cambia |
| Forme modificate | 1 | `people`: resta un tipo di entità, ma **non è una forma di autorità**. Indica una comunità culturale, non può avere caratteristiche politiche e non è un valore ammesso per `authority_form`. |
| Definizioni precisate | 14 | condizioni d'uso, differenze e limiti scritti qui sotto (la 5.1 dava solo il nome) |
| Nuove forme di autorità | 0 | — |
| Nuovi tipi di entità | 1 | `political_organization`: organizzazione di cui si conosce l'esistenza ma non la forma. Non è una forma di autorità: serve a non obbligare a scegliere una forma senza prove. |

Il tipo di entità `territory` (un luogo), introdotto dalla Fase 5.2 per le affermazioni sulla presenza umana, non è una forma di autorità.

**Uso del catalogo.** Il catalogo ha due usi:

- il `kind` di un'entità è la forma prevalente con cui è stata registrata;
- le affermazioni `authority_form` dichiarano, con fonti e periodo, una o più forme.

I valori ammessi per `authority_form` sono le 13 forme qui sotto più `other`; il catalogo non è duplicato. Diverse forme della 5.1 sono insieme tipologie (§3): la tipologia organizzativa si dichiara a parte, con `organization_type`.

## 2. Le forme

Per ogni forma: definizione, condizioni d'uso, differenze, sovrapposizioni ammesse, quando non usarla, limiti e tipologie compatibili.

### `centralized_state`
- **Definizione.** Un'autorità centrale riconoscibile esercita funzioni su tutto il territorio, attraverso organi o funzionari.
- **Condizioni.** Le fonti attestano un centro decisionale e un apparato amministrativo, fiscale o giudiziario che ne dipende.
- **Differenze.** Rispetto a `kingdom` non presuppone una legittimità dinastica. Rispetto a `empire` non presuppone il dominio su altre organizzazioni.
- **Sovrapposizioni.** Con `kingdom`, `empire` e `religious_authority`.
- **Non usarla** solo perché esiste un sovrano o un nome di regno: la centralizzazione non si deduce da un'autorità riconosciuta.
- **Limiti.** Il grado di centralizzazione si misura meglio con la dimensione `power_distribution`.
- **Tipologie.** `state`, `dynastic_realm`, `empire_or_supraregional`, `autonomous_city`.

### `kingdom`
- **Definizione.** Un'autorità monarchica, in cui una persona o una famiglia regnante occupa il vertice.
- **Condizioni.** Sono attestati un titolo monarchico e la sua trasmissione o assegnazione.
- **Differenze.** Rispetto a `centralized_state` riguarda il vertice, non l'apparato. Rispetto a `chiefdom` presuppone un titolo riconosciuto oltre la scala locale.
- **Sovrapposizioni.** Con `centralized_state`, `religious_authority` e `shared_authority` (co-reggenze).
- **Non usarla** per tradurre ogni titolo di capo con «re». Il titolo usato dalle fonti va riportato come nome (`names[]`).
- **Limiti.** La successione ereditaria non è implicita: si dichiara con `succession`.
- **Tipologie.** `dynastic_realm`, `state`, `empire_or_supraregional`.

### `empire`
- **Definizione.** Una supremazia esercitata su più territori e organizzazioni, con gradi diversi di controllo diretto.
- **Condizioni.** È documentata la subordinazione di altre organizzazioni o regioni: relazioni `subordination`, `tributary`, `vassalage`.
- **Differenze.** Rispetto a `kingdom` conta la pluralità degli ordinamenti subordinati, non il titolo.
- **Sovrapposizioni.** Con `kingdom`, `centralized_state` e `religious_authority`.
- **Non usarla** per un'organizzazione solo grande, o solo perché la storiografia la chiama «impero».
- **Limiti.** L'amministrazione diretta e uniforme dei territori subordinati non è implicita.
- **Tipologie.** `empire_or_supraregional`.

### `city_state`
- **Definizione.** Una comunità urbana le cui istituzioni esercitano un'autorità politica autonoma.
- **Condizioni.** Sono attestate istituzioni cittadine con poteri propri: consiglio, magistrature, leggi.
- **Differenze.** Rispetto a `centralized_state` il centro è la città e il territorio esterno è facoltativo.
- **Sovrapposizioni.** Con `confederation` (città federate) e `shared_authority`.
- **Non usarla** per qualunque capitale o grande città.
- **Limiti.** L'autonomia può essere parziale: si dichiara con relazioni `autonomy` e `subordination`.
- **Tipologie.** `autonomous_city`, `state`, `commercial`.

### `confederation`
- **Definizione.** Più unità autonome partecipano a strutture comuni con competenze limitate.
- **Condizioni.** Sono attestati organi o pratiche comuni (assemblee, difesa, giustizia) e l'autonomia delle parti.
- **Differenze.** Rispetto a `shared_authority` esiste una struttura comune riconoscibile. Rispetto a una federazione le parti restano la fonte dell'autorità.
- **Sovrapposizioni.** Con `chiefdom`, `city_state` e `community_organization` (le parti).
- **Non usarla** per alleanze occasionali (relazione `alliance`) o per gruppi che condividono solo una cultura.
- **Limiti.** La distinzione da una federazione è spesso discussa: va registrata come controversia.
- **Tipologie.** `confederation`, `federation_or_union`.

### `regional_authority`
- **Definizione.** Un'autorità su una regione, non riducibile a uno Stato: per esempio un governatore autonomo o un potere sovralocale.
- **Condizioni.** È documentato un potere su un'area più ampia di una comunità, senza attributi statali completi.
- **Differenze.** Rispetto a `chiefdom` non presuppone legami di parentela o un capo. Rispetto a `centralized_state` non presuppone apparati.
- **Sovrapposizioni.** Con `customary_system` e `religious_authority`.
- **Non usarla** come etichetta di comodo per ciò che non si conosce: in quel caso c'è `political_organization`.
- **Limiti.** Categoria ampia: va precisata con le dimensioni.
- **Tipologie.** `local_or_community`, `state`, `other`.

### `chiefdom`
- **Definizione.** Un'autorità di capi su più comunità, di solito con gerarchie di rango e legami di parentela o clientela.
- **Condizioni.** Sono attestati capi con autorità su più villaggi o gruppi.
- **Differenze.** Rispetto a `community_organization` c'è un vertice personale. Rispetto a `kingdom` manca un titolo monarchico o un apparato.
- **Sovrapposizioni.** Con `confederation` e `customary_system`.
- **Non usarla** come sinonimo di «organizzazione non europea»: è un'interpretazione antropologica, da citare con la sua fonte.
- **Limiti.** Il termine è discusso in letteratura: confidenza `authority_form` separata.
- **Tipologie.** `local_or_community`, `confederation`.

### `customary_system`
- **Definizione.** Un'autorità fondata su norme consuetudinarie, applicate da figure o istituti riconosciuti.
- **Condizioni.** Sono attestate norme e chi le applica (anziani, giudici consuetudinari).
- **Differenze.** Descrive la fonte delle regole, non la forma del vertice.
- **Sovrapposizioni.** Con quasi tutte le altre forme.
- **Non usarla** per riempire un vuoto documentario («qui ci sarà stato il diritto consuetudinario»).
- **Limiti.** Le fonti spesso sono successive o esterne: la confidenza cronologica va dichiarata.
- **Tipologie.** `local_or_community` e qualunque altra.

### `community_organization`
- **Definizione.** Un'organizzazione di villaggio, lignaggio, clan o gruppo locale, con decisioni proprie.
- **Condizioni.** Sono attestate pratiche decisionali o istituzioni del gruppo.
- **Differenze.** Rispetto a `people` è un'organizzazione con autorità, non un'identità. Rispetto a `decentralized_polity` è una singola unità.
- **Sovrapposizioni.** Con `customary_system` e `confederation` (come parte).
- **Non usarla** per una popolazione di cui si conosce solo il nome.
- **Limiti.** La scala è variabile: si dichiara con le relazioni territoriali.
- **Tipologie.** `local_or_community`.

### `decentralized_polity`
- **Definizione.** Un insieme politico senza autorità centrale permanente, coordinato da istituzioni diffuse.
- **Condizioni.** È attestata un'azione politica comune senza un vertice stabile: per esempio assemblee o mediazioni.
- **Differenze.** Rispetto a `confederation` manca una struttura comune formalizzata. Rispetto a `community_organization` comprende più unità.
- **Sovrapposizioni.** Con `customary_system` e `religious_authority`.
- **Non usarla** per dire «senza Stato» in senso negativo: descrive un'organizzazione, non una mancanza.
- **Limiti.** —
- **Tipologie.** `local_or_community`, `confederation`.

### `shared_authority`
- **Definizione.** Un'autorità esercitata in comune da più soggetti sullo stesso ambito: condomini, co-reggenze, co-principati.
- **Condizioni.** Sono attestati i titolari e l'ambito condiviso.
- **Differenze.** Rispetto a `confederation` i titolari non formano una nuova organizzazione.
- **Sovrapposizioni.** Con tutte. Sul territorio è affiancata dalla relazione `shared`.
- **Non usarla** per autorità solo sovrapposte con competenze diverse: in quel caso sono più relazioni `jurisdiction` o `authority_over`.
- **Limiti.** —
- **Tipologie.** qualunque.

### `community_without_permanent_center`
- **Definizione.** Una comunità con autorità propria, mobile o senza un centro permanente (nomadismo, transumanza).
- **Condizioni.** Sono attestati mobilità e un'autorità del gruppo.
- **Differenze.** Rispetto a `community_organization` manca un luogo stabile.
- **Sovrapposizioni.** Con `chiefdom` e `confederation`.
- **Non usarla** per popolazioni solo poco documentate.
- **Limiti.** Il territorio si descrive con `frequented` o `seasonal_use`, mai `control` esclusivo senza prova.
- **Tipologie.** `local_or_community`, `confederation`.

### `religious_authority`
- **Definizione.** Un'istituzione o figura religiosa che esercita poteri politici, giuridici, amministrativi o diplomatici.
- **Condizioni.** Sono documentati poteri che vanno oltre il culto.
- **Differenze.** Non è una teocrazia: può affiancare un'altra autorità politica, con una relazione `jurisdiction` con `competences: [religion, …]`.
- **Sovrapposizioni.** Con tutte.
- **Non usarla** per una comunità di fedeli (`people`) o per il solo culto.
- **Limiti.** Il governo teocratico si dichiara con `legitimacy: religious` più un tipo territoriale.
- **Tipologie.** `religious` e qualunque altra.

### `other`
- **Definizione.** Una forma documentata che non rientra nelle precedenti.
- **Condizioni.** `notes` descrive la forma con la fonte.
- **Non usarla** come prima scelta per comodità. Le forme ricorrenti in `other` sono candidate a un nuovo valore.

### `people` (non è una forma di autorità)
- Una comunità culturale, linguistica, religiosa o sociale. Resta un tipo di entità valido: lo usa il censimento della 5.2.
- Non può avere caratteristiche politiche, relazioni politiche o relazioni territoriali di autorità (`organization.not_political`).
- Può essere oggetto di `authority_over`.

## 3. Forme e tipologie

| Forma (5.1) | È anche una tipologia? | Tipologia corrispondente |
|---|---|---|
| `centralized_state` | sì | `state` |
| `kingdom` | sì | `dynastic_realm` |
| `empire` | sì | `empire_or_supraregional` |
| `city_state` | sì | `autonomous_city` |
| `confederation` | sì | `confederation` |
| `religious_authority` | in parte | `religious` |
| `community_organization`, `decentralized_polity`, `community_without_permanent_center`, `chiefdom` | in parte | `local_or_community` |
| `regional_authority`, `customary_system`, `shared_authority` | no | — |

Per non perdere i dati esistenti, le forme della 5.1 restano usabili come `kind`. La tipologia si dichiara con `organization_type`; la corrispondenza della tabella è indicativa e non viene applicata automaticamente.

## 4. Dimensioni descrittive

Ogni dimensione è un tipo d'informazione distinto. Ogni affermazione ha fonti, periodo e confidenza propri. Nessuna dimensione è obbligatoria e una può essere nota mentre un'altra resta sconosciuta. Non ci sono deduzioni automatiche: per esempio la successione ereditaria non prova uno Stato centralizzato.

| Dimensione (`information_type`) | Valori |
|---|---|
| `legitimacy` (fonte della legittimità) | `dynastic`, `elective`, `hereditary`, `religious`, `customary`, `communal`, `military`, `institutional`, `treaty`, `other`, `unknown` |
| `power_distribution` | `highly_centralized`, `centralized`, `distributed`, `confederal`, `federal`, `polycentric`, `decentralized`, `undetermined` |
| `decision_making` | `individual`, `council`, `assembly`, `community_consensus`, `representation`, `collective`, `mixed`, `unknown` |
| `succession` (successione o selezione) | `hereditary`, `elective`, `designation`, `appointment`, `consensus`, `rotation`, `cooptation`, `other`, `unknown` |
| `competence` (ambiti di competenza) | `administration`, `justice`, `defense`, `taxation`, `trade`, `religion`, `resource_management`, `external_relations`, `other` |
| `mobilization` (capacità di mobilitazione) | `economic_resources`, `labour`, `military_forces`, `tribute`, `community_resources`, `trade_networks`, `other` |
| `institution` (organo o carica) | `label` obbligatorio (il nome dell'organo); `values` = le sue competenze |

Più valori nella stessa affermazione sono ammessi, per esempio una legittimità `dynastic` e `religious`; lo stesso valore non può ripetersi.
