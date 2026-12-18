# Fonti, licenze, provenienza e revisione dei dati

Questo documento spiega come AETERNUM registra le fonti dei dati, come ne
verifica le licenze e come collega ogni dato storico alle fonti che lo
sostengono. **Non è una consulenza legale**: le regole automatiche controllano
coerenza e completezza dei metadati, non la validità giuridica di una licenza.

## 1. Cinque livelli di licenza, da non confondere

| Livello | Dove | Licenza | Obblighi |
|---|---|---|---|
| Codice del gioco | `src/`, `tests/`, `scripts/`, `cmake/` | MIT (`LICENSE`) | mantenere l'avviso di copyright |
| Dati scritti dal progetto | `data/world/`, `data/campaigns/`, `data/provenance/` | MIT, salvo che derivino da una fonte con licenza diversa (vedi sotto) | — |
| Dati geografici | Natural Earth, scaricati in `data/geo/raw/`, derivati in `data/geo/build/` | pubblico dominio | nessuno (credito facoltativo "Made with Natural Earth.") |
| Province provvisorie del mondo | Natural Earth admin-1 1:10m (`data/world/provinces/mondo`) | pubblico dominio | nessuno; geometrie moderne, mai storiche |
| Riferimenti amministrativi moderni | ISTAT 2026, scaricati in `data/reference/raw/`, copie WGS84 in `data/reference/build/` (non in git) | CC BY 4.0 | attribuzione con link alla licenza e indicazione delle modifiche; vale anche per le geometrie di provincia derivate (`modern_reference`) |
| Dati storici di terzi | nessuno ancora usato; candidati nel registro | quella di ciascuna fonte | quelli di ciascuna fonte |
| Librerie e strumenti | `THIRD_PARTY.md` | zlib, Boost, ISC, MIT, BSD-3, Apache-2.0 | vedi `THIRD_PARTY.md` |

La licenza MIT del gioco **non** rende compatibile un dataset. Un dato copiato o
derivato da una fonte resta soggetto alla licenza di quella fonte: per esempio,
dati derivati da una fonte CC BY-SA vanno distribuiti con licenza CC BY-SA e
con l'attribuzione richiesta, anche dentro un progetto MIT.

In molti ordinamenti i fatti storici in sé (chi possedeva una città in un certo
anno) non sono coperti da diritto d'autore, ma la selezione, la struttura e le geometrie di un
dataset possono esserlo (e in alcuni ordinamenti esiste un diritto sui generis
delle banche dati). Per questo non si copiano geometrie o tabelle da fonti con
licenza incompatibile, nemmeno "rielaborandole": se il caso è dubbio, la fonte
resta `pending_review`.

## 2. Il registro centrale: `data/sources/registry.json`

Un solo registro per tutte le fonti, geografiche e storiche. Il manifest di
download `data/geo/sources.json` rimanda al registro con `"source"` e conserva
solo ciò che serve a scaricare e verificare i file (URL e hash git di ogni file):
licenza, versione e revisione della fonte stanno nel registro, una volta sola.

### Campi

| Campo | Obbligatorio | Contenuto |
|---|---|---|
| `id` | sì | `snake_case`, stabile, univoco |
| `title`, `creator` | sì | titolo; autore o istituzione responsabile |
| `publisher` | no | ente che pubblica, se noto |
| `url` | sì per le fonti digitali | URL ufficiale (http/https); le fonti a stampa e d'archivio (`medium`) non ne hanno bisogno |
| `dataset_version` | no | versione del dataset |
| `accessed_at` | no (avviso se `in_use`) | data di consultazione `YYYY-MM-DD`, non futura |
| `publication_date` | no | `YYYY`, `YYYY-MM` o `YYYY-MM-DD` |
| `license.name`, `license.spdx`, `license.url` | `name` sì | licenza dichiarata, identificativo SPDX se esiste |
| `license.status` | sì | vedi §3 |
| `license.attribution_required` | sì | `yes` / `no` / `conditional` / `unknown` |
| `license.redistribution_allowed` | sì | idem |
| `license.share_alike_required` | sì | idem |
| `license.attribution_text`, `license.conditions` | no | testo di attribuzione; condizioni e dubbi |
| `license.evidence[]` | sì per gli stati `verified_*` | `url`, `quote` (parole esatte dei termini), `checked_at`, `checked_by` |
| `data_type[]` | sì | categorie, per esempio `historical_borders`, `place_names` |
| `historical_period` | sì | `from`, `to` (date parziali o vuoto) e `note` |
| `geographic_coverage` | sì | area coperta |
| `checksum` | no | `{algorithm, value}`: `sha256`, `sha1`, `sha512`, `git-blob-sha1`, esadecimale minuscolo |
| `checksums_in` | no | file con gli hash dei singoli file (Natural Earth: `data/geo/sources.json`) |
| `notes` | no | metodo, limiti, affidabilità |
| `usage` | sì | `in_use` / `candidate` / `excluded` |
| `review` | sì | stato e storia della revisione (§4) |

La Fase 5.1 ha aggiunto campi bibliografici facoltativi (`source_class`, `source_type`, `medium`, `languages`, `edition`, `isbn`, `doi`, `content_updated_at`, `archive`, `limitations`, `supersedes`, `depends_on`): sono descritti in [history/HISTORICAL_SOURCES_REGISTER.md](history/HISTORICAL_SOURCES_REGISTER.md) §1.1.

Ciò che non è stato verificato resta vuoto o `unknown`: non si inventano date,
autori, versioni, licenze o hash. Una chiave sconosciuta produce un avviso,
perché quasi sempre è un errore di battitura.

## 3. Stati della licenza

| Stato | Significato | Uso nei pacchetti ufficiali |
|---|---|---|
| `verified_compatible` | i termini sono stati letti e citati (`evidence`), consentono redistribuzione e opere derivate senza vincoli d'uso | sì, rispettando attribuzione ed eventuale share-alike |
| `verified_incompatible` | i termini sono stati letti e citati e vietano l'uso previsto | **mai** |
| `pending_review` | termini letti ma con un dubbio aperto (licenza per elemento, share-alike da decidere, provenienza a monte incerta) | no |
| `unknown` | termini non trovati o non letti | no |

Criteri per `verified_compatible`:

- pubblico dominio, CC0, CC BY 4.0 o licenza equivalente che consenta uso
  commerciale, modifica e redistribuzione;
- `redistribution_allowed` non può essere `no` né `unknown`; il validatore
  rifiuta anche identificativi SPDX con clausole NC (non commerciale) o ND
  (nessuna opera derivata), incompatibili con un progetto open source;
- almeno una citazione testuale dei termini con URL e data.

**Share-alike (CC BY-SA, ODbL).** È compatibile con la redistribuzione, ma i
dati derivati devono mantenere la stessa licenza. Il progetto non ha ancora
deciso se i pacchetti ufficiali conterranno dati share-alike (servirebbe un
pacchetto dati separato con la sua licenza): fino a quella decisione queste
fonti restano `pending_review`.

Gratuito, pubblicamente accessibile o "open" non vuol dire compatibile. Un URL
raggiungibile non dice nulla sulla licenza.

## 4. Workflow di revisione

Lo stesso workflow vale per le fonti e per i singoli dati.

```
draft ──► in_review ──► verified ──► needs_revision
  ▲           │  │                       │   │
  │           │  └──► rejected ──► draft │   │
  │           └──► needs_revision ◄──────┘   │
  └──────────────────────────────────────────┘ (needs_revision -> draft)
```

| Da | A |
|---|---|
| `draft` | `in_review` |
| `in_review` | `verified`, `needs_revision`, `rejected` |
| `needs_revision` | `in_review`, `draft` |
| `verified` | `needs_revision` (nuove evidenze riaprono il dato) |
| `rejected` | `draft` (riaperto con nuovo materiale) |

Ogni passaggio è registrato in `review.history` con `from`, `to`, `by`, `at` e
una nota. Il validatore controlla che la storia parta da `draft`, usi solo
passaggi ammessi, abbia date non decrescenti e non future, e finisca nello stato
dichiarato.

Chi rivede: `github:<utente>` o `person:<nome>` per le persone;
`assistant:<nome>` per un assistente IA, `automation:<nome>` per uno script.
**Solo una persona può portare un dato o una fonte a `verified`.** Non serve
essere riconosciuti come esperti: serve che la revisione sia tracciata e che le
evidenze permettano a chiunque di ripeterla. Non si scrive mai l'identità di
qualcun altro: ognuno registra il proprio passaggio.

Una fonte può essere `verified` solo se la sua licenza è `verified_compatible`.

## 5. Provenienza dei dati: `data/provenance/`

Ogni file di dati storici o di gioco ha un file di provenienza:

| Dati | Provenienza |
|---|---|
| `data/campaigns/<id>/campaign.json` | `data/provenance/campaigns/<id>.json` |
| `data/world/provinces/<set>.json` | `data/provenance/province_sets/<set>.json` |

Un file mancante, o un file di provenienza senza dati corrispondenti, è un errore.

```json
{
  "schema": "aeternum-provenance/1",
  "dataset": "campaign:demo_1444",
  "target": "data/campaigns/demo_1444/campaign.json",
  "distribution": "development",
  "defaults": { "kind": "design_choice", "rationale": "...", "review": { "status": "draft" } },
  "claims": [
    {
      "id": "<campagna>.<provincia>.owner",
      "subject": "province:<id provincia>",
      "field": "owner",
      "value": "<TAG>",
      "kind": "attested",
      "sources": [ { "source": "<id del registro>", "citation": "<volume, pagina, carta o URL preciso>", "accessed_at": "<AAAA-MM-GG>" } ],
      "valid_from": "<AAAA[-MM[-GG]]>",
      "valid_to": "<AAAA[-MM[-GG]]>",
      "confidence": "high",
      "alternatives": [ { "value": "...", "sources": [ ... ], "note": "..." } ],
      "rationale": "perché si è scelto questo valore, soprattutto se le fonti divergono",
      "review": { "status": "in_review", "history": [ { "from": "draft", "to": "in_review", "by": "github:...", "at": "2026-11-02" } ] }
    }
  ]
}
```

- `subject` e `field` devono esistere nei dati (`province:<id>`,
  `nation:<TAG>`, `campaign`, `set`); un refuso è un errore.
- `value`, se presente, deve coincidere con il valore nei dati: la provenienza
  non può descrivere un dato diverso da quello distribuito.
- `defaults` descrive in blocco i campi senza dichiarazione esplicita. È ammesso
  solo nei dati `development`: nei dati `official` ogni valore richiede la sua
  dichiarazione.

### Tipi di dichiarazione (`kind`)

| `kind` | Significato | Regole |
|---|---|---|
| `attested` | affermato da una fonte | almeno una fonte con citazione precisa |
| `interpretation` | giudizio storiografico costruito su fonti | fonti + `confidence` (avviso se manca) |
| `estimate` | stima quantitativa (popolazione, rendite) | fonti + `estimate_method` (avviso se manca); non va presentata come fatto certo |
| `design_choice` | scelta di gioco, non affermazione storica | `rationale` obbligatorio; nessuna fonte richiesta |
| `unknown` | informazione non nota | nessun `value` |

Una bozza (`draft`) può ancora mancare di fonti (avviso); da `in_review` in poi
è un errore.

### Confidenza (scala documentata, distinta dalla revisione)

| Livello | Quando |
|---|---|
| `high` | fonti primarie o studi concordi; nessuna divergenza nota |
| `medium` | una sola fonte affidabile, o fonti con differenze minori |
| `low` | fonti scarse, tarde o in disaccordo; ricostruzione plausibile |
| `insufficient` | le prove non bastano per affermare nulla (Fase 5.1) |

La confidenza è facoltativa e non è un numero: dice quanto è solido il dato,
non se è stato rivisto. Un dato `verified` può avere confidenza `low` se le
fonti sono povere e questo è dichiarato.

### Fonti in disaccordo

Si registra il valore scelto con le sue fonti e ogni alternativa in
`alternatives` (valore, fonti, nota). `rationale` diventa obbligatorio: il
validatore non accetta una scelta tra fonti discordanti senza motivazione. I
casi controversi restano `in_review` finché una persona non li valuta, e si
segnalano nella pull request.

### Quando un dato è `verified`

Il validatore rifiuta `verified` se manca anche una sola di queste evidenze:

1. ogni fonte citata esiste nel registro;
2. ogni citazione è abbastanza precisa da ritrovare l'informazione;
3. i tipi `attested`, `interpretation`, `estimate` hanno almeno una fonte;
4. un passaggio a `verified` è stato registrato da una persona;
5. nei dati `official`, ogni fonte ha licenza `verified_compatible` e non è `excluded`.

La sintassi corretta non basta: il giudizio storico resta umano.

### Livello di ricerca storica (Fase 5.1)

Una dichiarazione può citare nel campo facoltativo `research` le affermazioni storiche su cui si regge (`data/history/research/*.json`, schema `aeternum-research/1`). Il validatore controlla che il `kind` sia compatibile con la categoria dell'affermazione e che i contenuti ufficiali si reggano solo su affermazioni approvate. Metodo e schema: [history/HISTORICAL_METHODOLOGY.md](history/HISTORICAL_METHODOLOGY.md), [history/HISTORICAL_PROVENANCE_SCHEMA.md](history/HISTORICAL_PROVENANCE_SCHEMA.md).

## 6. Distribuzione

`distribution: development` (bozze, dimostrazioni): le fonti incompatibili o
escluse producono avvisi, così il problema è visibile ma il lavoro può continuare.

`distribution: official` (contenuti dei pacchetti ufficiali): fonti
incompatibili, escluse o con licenza non verificata sono **errori**.

Il **controllo di rilascio** (`aeternum_validate --release`, eseguito dalla CI sui
tag `v*`) blocca inoltre:

- fonti `in_use` non approvate da una persona;
- dichiarazioni non `verified` nei dati `official`;
- `defaults` nei dati `official`;
- valori dei dati `official` privi di dichiarazione.

Un pacchetto ufficiale va costruito solo da un tag che supera questo controllo.
I dati `development` (oggi `demo_1444` e `italia_pilota`) non vanno nei
pacchetti ufficiali.

## 7. Attribuzione

`aeternum_validate --credits` elenca le fonti in uso con licenza e testo di
attribuzione; la stessa lista va riportata nei crediti di ogni pacchetto. Se una
fonte richiede attribuzione e il testo non è registrato, il validatore lo
segnala. Le librerie software sono elencate in `THIRD_PARTY.md`.

## 8. Come aggiungere una fonte

1. Leggi i termini d'uso **del dataset specifico** (non del sito in generale:
   singoli dataset possono avere termini diversi; non confondere la licenza dei
   dati con quella del software che li produce).
2. Aggiungi una voce al registro con `usage: "candidate"` e `review.status: "draft"`.
3. Copia in `license.evidence` le frasi esatte dei termini con URL e data. Se i
   termini non si trovano: `status: "unknown"`. Se c'è un dubbio:
   `pending_review` e spiega il dubbio in `conditions`.
4. Compila obblighi (`attribution_required`, `redistribution_allowed`,
   `share_alike_required`) solo con ciò che i termini dicono; altrimenti `unknown`.
5. Descrivi affidabilità e limiti in `notes`.
6. Porta la voce a `in_review` registrando il tuo passaggio e apri una pull
   request con il modello "dati storici".
7. Un'altra persona verifica i termini e, se tutto torna, registra `verified`.
   Solo allora la fonte può passare a `in_use` per contenuti ufficiali.

## 9. Fonti valutate (23 ottobre 2026)

Verifiche svolte da un assistente IA (`assistant:claude`) leggendo le pagine
ufficiali: sono note di ricerca da confermare, non approvazioni.

| Fonte | Uso | Licenza | Stato | Nota principale |
|---|---|---|---|---|
| Natural Earth 5.1.2 | in uso (geografia) | pubblico dominio | `verified_compatible`, revisione `in_review` | alcuni contributi terzi concessi "per creare una mappa di base del mondo", uso conforme; serve l'approvazione di un maintainer |
| Wikidata | candidata | CC0 (solo dati strutturati) | `verified_compatible`, `draft` | il testo di altri namespace è CC BY-SA; affidabilità legata ai riferimenti delle singole affermazioni |
| OpenHistoricalMap | candidata | CC0 salvo diversa indicazione per elemento | `pending_review` | elementi con `license=*` CC BY / CC BY-SA; coste OSM CC BY-SA 2.0 |
| historical-basemaps (Ourednik) | candidata | file GPL-3.0 nel repository | `pending_review` | non è dichiarato se copre i dati; dati "raccolti e adattati da fonti diverse"; istantanee 1400–1815 |
| Seshat Global History Databank | candidata | CC BY-SA 4.0 (dati pubblici) | `pending_review` | share-alike da decidere; termini senza versione né data |
| World Historical Gazetteer | candidata | non accertata | `unknown` | pagina delle licenze non leggibile; dataset con licenze proprie |
| ISTAT, confini amministrativi 2026 (generalizzati) | in uso (riferimento per l'editor e per le geometrie `modern_reference`) | CC BY 4.0 (note legali del sito) | `verified_compatible`, revisione `in_review` | il titolo delle note legali rimanda alla 3.0 IT, il testo dice 4.0: da confermare; dati moderni, mai prova di un confine del 1444 |
| Natural Earth, poligoni marini (`ne_10m_geography_marine_polys`) | in uso dalla Fase 2.4 (zone marittime, docs/seas.md) | pubblico dominio (come Natural Earth) | come Natural Earth | delimitazioni cartografiche convenzionali, non limiti ufficiali |
| Wikipedia (inglese): voci *Ducat*, *Florentine florin*, *Hungarian ducat*, *Akçe*, *French livre*, *Pound sterling*, *Maravedí* | in uso (valute, `data/rules/currencies.json`) | testo CC BY-SA 4.0; si usano solo fatti (pesi, titoli, nomi), nessun testo copiato | consultata il 28 ottobre 2026 da `assistant:claude`, da verificare | fonte terziaria: contenuti metallici del ducato (dal 1284) e del fiorino (dal 1252) stabili, ducato ungherese non datato; nessun rapporto oro/argento del XV secolo trovato |
| J. H. Munro, «Medieval Monetary Problems: Bimetallism and Bullionism», *Journal of Economic History* 43/1 (1983), 294–298, doi:10.1017/S0022050700029351 | consultata, **non usata** | articolo a pagamento; la copia PDF sul sito dell'autore è una scansione senza testo leggibile | 28 ottobre 2026, `assistant:claude` | cercata per il rapporto oro/argento: nessun valore verificabile per il 1444; le cifre del XIV secolo sono arrivate solo da un riassunto di seconda mano, non verificato sul testo |
| IHO S-23 (Marine Regions) | non usata | non verificata | `unknown` | da valutare prima di qualsiasi uso; non necessaria per le zone attuali |
| Euratlas Periodis | **esclusa** | proprietaria | `verified_incompatible` | la licenza vieta di distribuire i dati vettoriali e di ricostruire l'atlante |
| Wikipedia in inglese (`wikipedia_en`, 26 ottobre 2026) | in uso dalla Fase 2.5 come **riferimento bibliografico** del mondo al 1444 ([history.md](history.md)) | CC BY-SA 4.0 per il testo; i fatti non sono protetti | `verified_compatible` per l'uso come citazione, revisione `draft` | nessun testo copiato: titolo e revisione di ogni articolo in `data/history/1444/citations.json`; il contenuto non è stato confrontato affermazione per affermazione; attribuzione e share-alike diventerebbero obbligatori solo copiando testo, cosa esclusa |

### Fonti approvate (4 novembre 2026)

Il maintainer ha approvato queste due fonti alla chiusura di E3. Nel registro l'approvazione di una persona è lo stato `verified`; la voce è stata scritta da `assistant:claude` su sua istruzione, come dice la nota della voce.

| Fonte | Licenza | Identificativi | Citazione |
|---|---|---|---|
| CHELSA V2.1 (`chelsa_monthly`) | CC0 1.0 | dati doi:10.16904/envidat.686 | dati e modello citati separatamente (Karger et al. 2017, doi:10.1038/sdata.2017.122) |
| ModE-RA (`modera_valler2024`) | CC BY 4.0, documentata dal record WDCC; il record NOAA non pubblica un campo di licenza autonomo | WDCC doi:10.26050/WDCC/ModE-RA_s14203-18501; NOAA studio 38239, versione 1.0, doi:10.25921/e9ww-z810 | Valler et al. 2024, attribuzione completa |

L'approvazione riguarda la fonte e la sua licenza. Non è la validazione scientifica delle formule ambientali, che resta descritta voce per voce in [environment.md](environment.md).

## 10. Comandi

```powershell
build\release\bin\aeternum_validate.exe                 # regole strutturali (bloccanti in CI)
build\release\bin\aeternum_validate.exe --release       # controllo di rilascio
build\release\bin\aeternum_validate.exe --credits       # attribuzioni delle fonti in uso
```

Opzioni: `--root DIR`, `--today YYYY-MM-DD` (date di riferimento per i test),
`--github` (annotazioni nella pull request). Codici di uscita: 0 nessun errore,
1 errori, 2 uso errato.
