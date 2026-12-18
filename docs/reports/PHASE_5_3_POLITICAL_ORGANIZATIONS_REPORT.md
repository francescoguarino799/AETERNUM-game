# Fase 5.3 — Modello delle organizzazioni politiche e delle forme di autorità

16 dicembre 2026. Stato: **completata con riserve, in attesa di revisione del proprietario.** La Fase 5.4 non è iniziata.

Documenti della fase:

- [POLITICAL_ORGANIZATIONS_MODEL.md](../history/POLITICAL_ORGANIZATIONS_MODEL.md): modello concettuale;
- [AUTHORITY_FORMS.md](../history/AUTHORITY_FORMS.md): catalogo delle forme e delle dimensioni;
- [POLITICAL_ORGANIZATIONS_SCHEMA.md](../history/POLITICAL_ORGANIZATIONS_SCHEMA.md): schema tecnico.

Nessuna organizzazione storica è stata introdotta. Tutti i dati nuovi sono sintetici e marcati come tali.

---

## 1. Audit iniziale

**Livello di ricerca (5.1).**
- Schema `aeternum-research/1`: entità, affermazioni, censimento.
- 8 categorie epistemiche, 9 stati di revisione, 12 relazioni territoriali, confidenza per aspetto (6 aspetti), controversie con alternative, storia delle revisioni protetta dal confronto tra versioni.
- Le «15 forme di autorità» sono i valori di `kind` delle entità. La lista mescola tre cose diverse:
  - tipologie: `kingdom`, `empire`, `city_state`, `confederation`, `centralized_state`;
  - forme di esercizio dell'autorità: `customary_system`, `shared_authority`, `regional_authority`…;
  - una comunità culturale: `people`.

  Era il problema concettuale principale da risolvere.
- Il tipo d'informazione `political_relation` esisteva, ma senza un oggetto: una relazione tra due organizzazioni non era rappresentabile in modo strutturato.

**Censimento (5.2).**
- 1.217 record e 292 affermazioni, tutte su entità `people` (176) o `territory` (18).
- Nessuna classificazione A–E e nessuna organizzazione politica.
- Le categorie A–E del censimento richiedono già soggetti con un `kind` politico (`census.subject_kind`).

**Mondo di gioco** (`data/history/1444/`, Fase 2.5). Non sono stati modificati.
- `entities.json`: 304 entità, `entity_type` con 33 valori, `government_form` in testo libero. 99 entità sono senza capitale e 134 senza sovrano.
- `relations.json`: 14 tipi di relazione.

**Simulazione** (`src/sim/`). Stati per tag, governi, successioni ed elezioni. Nessun legame con il livello di ricerca. Non è stata modificata.

**Ripartizione.**
- Ricerca storica: `src/sources/research.*` e `data/history/research/`.
- Modello del mondo: `src/history/` e `data/history/1444/`.
- Simulazione: `src/sim/`.

Il collegamento previsto dalla 5.1 è il campo `research` della provenienza di gioco.

## 2. Decisioni concettuali

1. **Lo Stato è una tipologia fra dieci** (`organization_type: state`), non la base del modello. Un'organizzazione esiste con la sola identità.
2. **Una caratteristica corrisponde a un'affermazione.** Tipologia, forma di autorità, legittimità, distribuzione del potere, decisioni, successione, competenze, mobilitazione e istituzioni sono affermazioni distinte. Ognuna ha fonti, periodo, confidenza e revisione propri. Da qui derivano:
   - la provenienza per singola caratteristica;
   - le trasformazioni nel tempo, come affermazioni successive che non riscrivono le precedenti.
3. **Una comunità non è un'organizzazione.** `people` non può avere caratteristiche, relazioni politiche o relazioni territoriali di autorità, e il validatore lo impone. Una comunità può essere solo oggetto di `authority_over`.
4. **Nessun proprietario.** Le autorità multiple sono più affermazioni sulla stessa provincia o sulla stessa popolazione, con competenze diverse.
5. **Formale ed effettivo.** Ogni relazione politica dichiara la propria natura. Il controllo (`control`) è distinto dalla rivendicazione (`claimed`), che ora è una relazione separata.
6. **Identità e continuità.**
   - L'identità è l'entità; il cambio di nome è un nome con periodo.
   - Successioni, scissioni e fusioni sono relazioni di continuità tra entità che restano tutte nel registro.
   - Nessuna genealogia è automatica.

## 3. Architettura scelta

- **Estensione additiva di `aeternum-research/1`.** Nessuno schema nuovo, nessun secondo registro, nessuna migrazione.
- **Campi nuovi, tutti facoltativi:**
  - sulle affermazioni: `characteristic` e `relation`;
  - su `territory`: `competences` e `discontinuous`;
  - sulle entità: `description`.
- **Valori nuovi:**
  - 9 tipi d'informazione;
  - 2 relazioni territoriali (`jurisdiction`, `claimed`);
  - 1 tipo di entità (`political_organization`).
- **11 codici d'errore `organization.*`.** L'impronta usata dal confronto tra versioni comprende i campi nuovi solo se presenti, quindi le impronte esistenti non cambiano.
- **Mondo di gioco e simulazione:** solo documentazione. Il modello del mondo è descritto con una corrispondenza indicativa tra `entity_type` e tipi organizzativi; il modello di simulazione con una proposta di regole di giocabilità (§10, decisione D2). Nessun codice: sarebbe anticipare fasi successive.

## 4. Forme di autorità

1. **Mantenute: 15 su 15.** Gli id sono invariati e ogni dato esistente resta valido.
2. **Modificate: 1.** `people` resta un tipo di entità ma non è più una forma di autorità: non è un valore ammesso per `authority_form` e non può avere caratteristiche politiche. Le altre 14 hanno definizioni, condizioni d'uso, differenze e limiti scritti per la prima volta, senza cambiare significato.
3. **Nuove forme: 0.** È stato aggiunto un tipo di entità, `political_organization`, che non è una forma: serve a registrare un'organizzazione di cui si conosce l'esistenza ma non la forma, invece di forzarla in `other` o in una forma non provata.

Dimensioni descrittive aggiunte: legittimità, distribuzione del potere, modalità decisionali, successione, competenze, mobilitazione, istituzioni.

**Relazioni territoriali.** Le 12 sono mantenute. Ne sono state aggiunte 2, `jurisdiction` e `claimed`, perché le 12 non distinguevano la giurisdizione limitata a materie e la rivendicazione dalla sovranità. Tutte e due sono non esclusive per natura.

## 5. Tipologie organizzative

`state`, `dynastic_realm`, `empire_or_supraregional`, `confederation`, `federation_or_union`, `autonomous_city`, `local_or_community`, `religious`, `commercial`, `other`.

- Sono ammesse tipologie multiple.
- Non c'è una gerarchia obbligatoria.
- Le tipologie sono distinte dalle forme di autorità e dalla forma di governo.

## 6. Risposte puntuali

- **Organizzazioni non territoriali.** Un'entità politica senza affermazioni `territorial_relation`. Il caso sintetico 8, una rete commerciale, ha solo tipo, competenze e mobilitazione, ed è valido.
- **Autorità sovrapposte.** Più affermazioni sulla stessa provincia con relazioni non esclusive (`jurisdiction` con competenze, `shared`, `local_authority`), collegate da `overlaps`. Sulla stessa popolazione si usano più relazioni `authority_over` con competenze diverse (caso 9). Le relazioni non esclusive dichiarate esclusive sono errori.
- **Senza capitale o territorio esclusivo.** Capitale, sovrano, dinastia, confini e popolazione non sono mai obbligatori. Il territorio si descrive con `shared`, `frequented` o `seasonal_use`, senza `exclusive`. È il caso 16.

## 7. Casi di test

I 18 casi del brief sono nel file sintetico (23 entità, 42 affermazioni), descritti in [POLITICAL_ORGANIZATIONS_SCHEMA.md](../history/POLITICAL_ORGANIZATIONS_SCHEMA.md) §9. Tutti validano senza errori.

I 24 controlli richiesti sono in `tests/test_political_organizations_p53.cpp` (23 test, `P53_00`–`P53_24`):

- i punti 6 e 7 sono nello stesso test (`P53_06`);
- i punti 18 e 23 sono nello stesso test (`P53_18`): non serve una migrazione.

Altri controlli:

- Ogni violazione è provata modificando una copia del file sintetico.
- Il confronto tra versioni rileva una modifica silenziosa in tutti e quattro i campi nuovi.
- `P53_11` mostra che il censimento non accetta un'organizzazione generica come prova di uno Stato centralizzato.

## 8. Modifiche tecniche

- `src/sources/research.hpp`: `Characteristic`, `EntityRelation`, i campi nuovi di `ResearchClaim`, `TerritorySpec` e `HistoricalEntity`, le relazioni `Jurisdiction` e `Claimed`, `is_political_kind`.
- `src/sources/research.cpp`: vocabolari, `validate_organization_aspects`, impronta estesa, relazioni non esclusive.
- `src/sources/parse.cpp`: lettura dei campi nuovi.
- `src/sim/`, il formato dei salvataggi e i dati di gioco non sono stati modificati.

## 9. File

**Aggiunti:**
- `tests/test_political_organizations_p53.cpp`;
- `tests/fixtures/research/organizations_synthetic_p53.json`;
- `docs/history/POLITICAL_ORGANIZATIONS_MODEL.md`;
- `docs/history/AUTHORITY_FORMS.md`;
- `docs/history/POLITICAL_ORGANIZATIONS_SCHEMA.md`;
- questo rapporto.

**Modificati:**
- `src/sources/{research.hpp,research.cpp,parse.cpp}`;
- `tests/CMakeLists.txt`;
- `docs/history/HISTORICAL_METHODOLOGY.md` (§8.1 e §8.2);
- `docs/history/HISTORICAL_PROVENANCE_SCHEMA.md` (§4.1 e §4.2);
- `ROADMAP.md`.

## 10. Verifiche

| Controllo | Risultato |
|---|---|
| Build CI pulita | riuscita (`-Werror`); 7 avvisi, tutti in SDL3 e googletest (dipendenze esterne, preesistenti), 0 nel codice del progetto |
| Suite CI completa | **1.995 superati, 19 saltati, 0 falliti** (2.014 test, 261 suite) |
| Build Release | riuscita |
| Suite Release | **1.995 superati, 19 saltati, 0 falliti** (2.014 test) |
| Test della fase (`PoliticalOrganizations53.*`, 23) | tutti superati |
| Test 5.1, 5.2 e fonti (`HistoricalResearch51.*`, `ProvinceCensus52.*`, `Source*`) | superati: nessuna regressione |
| `aeternum_validate` | 0 errori, 1 avviso (licenza CC BY-SA del Flags Repository, preesistente) |
| Census 5.2, rigenerazione (`census_1444.js --check`) | gli 8 file sono identici byte per byte |
| Checksum world / demo / italia ai giorni 0, 1, 30, 365 | **12 su 12 invariati** (world `d5b24f7e4a9fe56a` / `9a530d9265590f75` / `efdfc5e8af20cb39` / `d78e97f8dc4c033c`; demo `4b31d1f10b5b4d7d` / `699544a1ba8590e3` / `4a4d79aeb7a23a9d` / `eef664286291dbe4`; italia `79acadd5bfd9eee0` / `e40065deeb7dbd06` / `13398fcf7801c628` / `5e9e95669dfbdfd0`) |

**Test saltati.**

Sono gli stessi 19 della Fase 5.2, con gli stessi nomi, in entrambe le suite. Nessun test della 5.3 è saltato.

- `Autosave44.Benchmark`
- `BenchStrategy38.MemoryDecisionsSaveAndLoad`
- `Campaign48.Benchmark`
- `Catalog46.Benchmark`
- `ChronicleBench37.CampaignsStressAndMeasures`
- `Continuity37B.ProbeFirstDivergenceAfterLoading`
- `DiplomacyBench.CostsCampaignsAndCrises`
- `Grib.ReadsARealEra5FileWhenOneIsGiven`
- `HeraldryBench.CostsAndCampaigns`
- `Integration49.Benchmark`
- `RebellionBalanceBench.Calibration`
- `RebellionBench.CostsAndBalance`
- `SaveCompatibilityBench.LoadsByFormat`
- `SaveFoundationBench.StepsOfASaveAndALoad`
- `SaveManagementBench.OperationsOfThePanelBySize`
- `Scenario45.Benchmark`
- `Selection47.Benchmark`
- `StateFormationBench.LongRunsAndCosts`
- `TerritoryBench.CostsAndCampaigns`

Motivazioni:

- 18 sono benchmark, che si eseguono solo con una variabile d'ambiente che indica il file di risultato (per esempio `AETERNUM_P43_BENCH`), perché misurano tempi e durano a lungo.
- `Continuity37B.ProbeFirstDivergenceAfterLoading` è una sonda diagnostica, anch'essa attivata da una variabile.
- `Grib.ReadsARealEra5FileWhenOneIsGiven` richiede un file ERA5 reale, che non è nel repository.

La suite Release ha registrato un tempo totale di circa 15 ore, perché il PC è andato in sospensione durante l'esecuzione. I risultati non ne risentono.

### 10.1 Controllo della storia su Linux

Il controllo non è verificato su Ubuntu. In questo ambiente non ci sono né WSL né Docker né una macchina Linux, e non ho fatto commit o push per avviare GitHub Actions.

Che cosa è stato fatto:

- **Revisione POSIX di `scripts/check_research_history.sh`.**
  - Nessun costrutto bash: niente `[[`, `local`, array o `$'...'`.
  - Solo `${1:-}`, `case`, `trap … EXIT`, `while read -r`, `$(...)`.
  - Usa `mktemp -d`, che non è POSIX ma è presente su Ubuntu (coreutils).
  - Nessun separatore di percorso Windows; i nomi dei file sono ASCII.
  - Il `.gitattributes` impone `eol=lf` e lo script non contiene CR.
- **Esecuzione con `bash --posix` (Git Bash su Windows)** su un repository git temporaneo, con un validatore finto:
  - estrae solo i `.json` del commit di base;
  - passa `--root . --research-base DIR --github`;
  - propaga il codice d'uscita del validatore, quindi la CI fallisce se il validatore fallisce;
  - con una base nulla o inesistente esce con 0 e lo dichiara.

Che cosa non è stato fatto:

- nessuna esecuzione con `dash`, la shell `sh` di Ubuntu;
- nessuna esecuzione del job GitHub.

Il rischio residuo è basso ma non nullo.

## 11. Limiti e problemi aperti

- **Coerenza temporale tra affermazioni non controllata.** Per esempio una relazione datata fuori dal periodo di esistenza dell'organizzazione non viene segnalata.
- **Vocabolari chiusi nel codice.** Un valore nuovo richiede una modifica di `research.cpp` e della documentazione.
- **Grado di subordinazione qualitativo**, su 4 livelli.
- **Base mancante o non raggiungibile nella CI** (primo push, force push): il controllo della storia non confronta nulla e passa. Un force push può aggirarlo. Vedi D4.
- **Il dataset di gioco della 2.5** (`entity_type`, `government_form`) non è collegato al modello di ricerca. La corrispondenza in [POLITICAL_ORGANIZATIONS_MODEL.md](../history/POLITICAL_ORGANIZATIONS_MODEL.md) §9 è indicativa.
- **Le riserve della 5.2 restano invariate:** fonti solo enciclopediche, nessuna revisione umana, decisioni D1–D6 aperte.

## 12. Decisioni per il proprietario

1. **D1 — Vocabolari.** Approvare le 10 tipologie, le 6 dimensioni con i loro valori, i 18 tipi di relazione politica e i 6 di continuità, oppure indicare modifiche prima che entrino dati reali.
2. **D2 — Giocabilità.** Quali organizzazioni potranno essere selezionate, possedere province, fare diplomazia o guerra. Proposta: solo le tipologie territoriali con controllo effettivo documentato; le altre come attori non giocabili.
3. **D3 — Dati di gioco 2.5.** Se e quando collegare le 304 entità di `entities.json` al modello di ricerca: una affermazione per caratteristica, con revisione umana.
4. **D4 — CI con base mancante.** Lasciare il passaggio silenzioso oppure far fallire il job quando la base di un push non esiste (force push). La seconda scelta è più sicura, ma blocca i force push legittimi.
5. **D5 — Prova su Linux.** Accettare la prima esecuzione su GitHub come prova, oppure predisporre un ambiente Linux locale (WSL) prima.
