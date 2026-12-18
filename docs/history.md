# Mondo storico al 1º gennaio 1444

Il livello storico della campagna iniziale: entità politiche, governanti,
relazioni, popoli, culture, religioni, lingue e l'attribuzione di **ogni**
provincia terrestre alla data del 1º gennaio 1444. È separato dalle geometrie
(le province non contengono mai un proprietario) e dalla campagna che il gioco
carica, che ne è un prodotto generato.

**Tutto è in bozza.** Nessun dato è `verified`: la verifica è un atto umano
(revisore `github:<utente>` o `person:<nome>`) che il generatore non compie mai.

Dalla Fase 5.1 la ricerca storica nuova segue la metodologia di
[history/HISTORICAL_METHODOLOGY.md](history/HISTORICAL_METHODOLOGY.md) e si
registra nel livello di ricerca (`data/history/research/`, schema in
[history/HISTORICAL_PROVENANCE_SCHEMA.md](history/HISTORICAL_PROVENANCE_SCHEMA.md)).
Questo dataset del 1444 non è stato convertito: resta il primo strato, con i
limiti dichiarati qui sotto.

## File

```
scripts/history/*.js              sorgente redazionale: un modulo per macroregione
data/history/1444/
  entities.json                   entità politiche (stati, signorie, leghe, chiefdom, ordini...)
  rulers.json                     governanti, solo se documentati alla data, con l'identità da Wikidata (docs/rulers.md)
  wikidata.json                   istantanea Wikidata dei governanti (CC0; scripts/history/wikidata_rulers.js)
  relations.json                  relazioni in vigore (vassallaggio, tributo, guerra, unioni...)
  territory.json                  regole territoriali: chi detiene ogni provincia
  peoples.json                    popoli senza Stato nel modello
  cultures.json, religions.json, languages.json   cataloghi
  regions.json                    censimento: macroregioni e sottoregioni
  gaps.json                       lacune di ricerca dichiarate
  citations.json                  articoli citati verificati con l'API di Wikipedia
  overrides.json                  (facoltativo) correzioni manuali, mai toccate dal generatore
  reports/coverage.{json,md}      copertura globale
  reports/<macroregione>.md       un rapporto per macroregione
  reports/changes.md              modifiche politiche dell'ultima rigenerazione
data/campaigns/world_1444/campaign.json        campagna generata (caricata dal gioco)
data/provenance/campaigns/world_1444.json      provenienza generata, un claim per fatto
```

## Modello

Le categorie sono distinte e non si sostituiscono a vicenda (il validatore lo
impone):

| Categoria | Che cos'è | Esempio |
|---|---|---|
| **Entità** (`entities.json`) | organizzazione politica che esercita autorità | Repubblica di Venezia, Sultanato di Kilwa, Confederazione muisca |
| **Popolo** (`peoples.json`) | gruppo umano senza Stato rappresentabile in questo modello | Sami, Mapuche, nazioni aborigene |
| **Cultura**, **religione**, **lingua** | cataloghi di classificazione; per un'entità indicano la corte o il gruppo dirigente, non tutta la popolazione | `italiana`, `islam_sunnita`, `nahuatl` |

Un popolo non può essere titolare di una provincia, una cultura non è un popolo,
un'entità non è una cultura. La cultura e la religione della popolazione di una
provincia **non** sono dedotte: restano non definite.

Un'entità ha id stabile (`[a-z0-9_]+`), tag di tre lettere stabile, nome e
varianti, date di inizio e fine (`YYYY[-MM[-DD]]`, vuota se ignota), tipo, forma
di governo, macroregione e sottoregione, capitale (provincia e nome, solo se
documentata), governante, culture, religioni e lingue di corte, signore
superiore, stato di verifica, confidenza, fonti, note e nota di esistenza.

**Stati di verifica**: `draft`, `in_review`, `verified`, `needs_revision`,
`disputed`, `unknown`. `verified` nel dataset è un errore: la verifica si
registra nella provenienza con un revisore umano.

**Confidenza**: `high`, `medium`, `low`. È un giudizio motivato (nota e fonte),
non una probabilità calcolata.

**Date**: un'entità è presente il 1º gennaio 1444 se la data di inizio è
anteriore. Una data nota solo come anno (`1444`) o mese (`1444-03`) che potrebbe
cadere dopo il 1º gennaio esclude l'entità: la Lega di Alessio (2 marzo 1444),
il sultanato Langah di Multan (1445) e la Grande Perm' (anni 1450) sono nel
dataset ma **non** nella campagna; Mayapán (caduta tra 1441 e 1461) è esclusa
come cessata e i suoi territori sono "frammentati".

## Province: sovranità, controllo, autorità locale, pretese

Ogni regola territoriale assegna un codice di regione moderna (`match.region`)
o un elenco di province e dice:

| Campo | Significato |
|---|---|
| `owner` | titolare della sovranità (uno solo, il più difendibile) |
| `controller` | chi controlla di fatto, se diverso (es. Francesco Sforza nella Marca, sovranità papale) |
| `local_authority` | potere locale sotto il titolare (Bentivoglio a Bologna, Signoria delle Isole) |
| `claims` | pretendenti: **non** cambiano mai il titolare (despotato di Serbia sulle terre occupate dagli ottomani) |
| `owner_status` | `attributed`, `uncertain`, `no_polity_identified`, `tributary_peoples`, `contested_frontier`, `fragmented`, `uninhabited` |
| `peoples`, `gap` | popoli presenti e lacuna di ricerca collegata |
| `confidence`, `basis`, `sources`, `notes` | motivazione e fonte |

La dipendenza (vassallaggio, tributo, appannaggio) è una relazione fra entità
(`relations.json`, `overlord_id`), non un attributo della provincia.

**Precedenza**: un elenco di province vince su una regola di regione; fra regole
dello stesso tipo vince l'ultima. Le correzioni di `overrides.json` si applicano
dopo tutte le regole, con autore (`by`), data e motivo obbligatori.

**Granularità.** Le province del mondo sono unità amministrative moderne di
primo livello (Natural Earth): ogni unità va al titolare **prevalente** del 1444
e i poteri minori al suo interno sono censiti come entità senza provincia propria
(29 nella campagna) o citati nelle note. Dove nessuna entità è documentabile la
provincia resta senza titolare, con i popoli presenti: nessuno Stato è inventato
a partire dai confini moderni.

## Pipeline

```sh
node scripts/history/run.js .                                   # 1. dataset da scripts/history/*.js
build/release/bin/aeternum_history titles                        # 2. elenco degli articoli citati
powershell -File scripts/check_history_sources.ps1               # 3. verifica dei titoli con l'API
build/release/bin/aeternum_history validate                      # 4. validazione (errori = uscita 1)
build/release/bin/aeternum_history build                         # 5. campagna, provenienza, rapporti
build/release/bin/aeternum_history build --check                 # in CI: i file sul disco sono la build del dataset
```

- **Id stabili.** Gli id di entità, popoli e relazioni sono scritti a mano; gli id
  delle regole derivano dal contenuto (`t.<titolare>.<prima provincia o regione>`);
  i tag delle entità sono letti da `entities.json` già esistente e conservati,
  le nuove entità ricevono il primo tag libero. I colori derivano dal tag, non
  dall'ordine. Il generatore non cancella entità.
- **Ripetibilità.** `build` dipende solo dal dataset: due esecuzioni producono
  file identici (`--check`, e il test `CheckedInCampaignIsTheBuildOfTheDataset`).
- **Aggiornare una regione.** Si modifica il modulo della macroregione
  (`europe.js`, `africa.js`, ...) e si rigenera: le altre regioni non cambiano e
  `reports/changes.md` elenca le province toccate.
- **Correzioni manuali** in `overrides.json`:

```json
{ "provinces": { "corsica": { "owner": "genova", "owner_status": "uncertain", "confidence": "low",
    "by": "github:revisore", "at": "2026-11-02", "reason": "...", "sources": [ ... ] } },
  "entities": { "venezia": { "color": "#4a7282", "by": "github:revisore", "at": "2026-11-02", "reason": "..." } } }
```

## Fonti e licenze

- **Wikipedia in inglese** (`wikipedia_en` nel registro) è usata **solo come
  riferimento bibliografico**: per ogni affermazione è indicato l'articolo; i
  fatti (date, titolari, governanti) sono riformulati, nessun testo è copiato.
  Licenza: CC BY-SA 4.0 per il testo; i fatti non sono protetti (citazioni da
  *Wikipedia:Copyrights* nel registro).
- I 922 articoli citati sono stati controllati uno per uno con l'API MediaWiki
  (`citations.json`: titolo risolto, `pageid`, revisione `lastrevid`, data). Il
  controllo prova che gli articoli esistono; **il contenuto non è stato
  confrontato affermazione per affermazione**. Per questo ogni dato resta
  `draft`.
- In `regions.json` ogni sottoregione indica opere scientifiche per la revisione
  (*The New Cambridge Medieval History* VII, *The Cambridge History of Africa*
  3, ecc.). **Non sono state consultate**: sono il punto di partenza per i
  revisori, non citazioni.
- Due elenchi di Wikipedia (*List of states during the Middle Ages*, *List of
  sovereign states in 1500*) sono stati usati solo come indice di controllo per
  non dimenticare entità, non come fonte di affermazioni.

## Nel gioco

Modalità 2 (mappa politica) con la campagna `world_1444`, predefinita:

- colore del titolare, **schiarito** se l'attribuzione è incerta; pergamena per
  le province senza titolare, più chiara se disabitate, più scura se frontiera
  contesa; legenda con i conteggi;
- clic su una provincia: titolare, attribuzione e confidenza, controllo
  effettivo, autorità locale, pretese, popoli, nota;
- scheda dello Stato titolare (dalla Fase 2.6, [political-map.md](political-map.md)): tipo e governo, capitale, sovrano (o "non
  identificato con certezza"), sovrano superiore, corte, relazioni, province,
  stato e confidenza, prima fonte;
- segnaposto delle capitali da un certo zoom (rosso se la provincia della
  capitale è tenuta da altri); il segnaposto sta nella provincia, non sulla città;
- **F3** (o `--debug`): regola che ha prodotto l'attribuzione, lacuna, fonti con
  la revisione dell'articolo, stato dell'entità.

## Limiti noti

- Granularità moderna: nel Sacro Romano Impero 13 unità tedesche per decine di
  principati; in India e in Africa grandi unità con più poteri.
- Copertura disomogenea: Europa e Asia quasi interamente attribuite; Africa,
  Americhe e Oceania con molte province senza titolare, perché le entità del
  1444 non sono documentabili a questa scala (vedi i rapporti per macroregione).
- Sovrani: 104 registrati, molti governanti del 1444 (Mali, Songhai, Kongo,
  Tuʻi Tonga, cazonci tarasco, zipa muisca) non sono identificabili con
  certezza e restano vuoti.
- Successioni, fusioni e divisioni dopo il 1444 non sono ancora modellate (fase
  successiva: evoluzione temporale).
- Nessun dato è stato rivisto da una persona.
