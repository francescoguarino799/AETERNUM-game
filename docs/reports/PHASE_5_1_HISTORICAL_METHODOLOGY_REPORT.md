# Fase 5.1 — Metodologia storica, fonti e provenienza dei dati

Data: 16 dicembre 2026. Autore: `assistant:claude`. Stato: **completata, in attesa della revisione del proprietario.**

---

## A. Obiettivo

Costruire l'infrastruttura metodologica, documentale e tecnica per le informazioni storiche di AETERNUM, prima di qualsiasi ricostruzione di organizzazioni politiche o territori (Priorità 5). La fase non aggiunge dati storici al gioco.

## B. Audit iniziale

Il repository aveva già buona parte dell'infrastruttura. La fase l'ha estesa; nessun sistema è stato duplicato.

| Elemento | Esisteva | Stato prima della 5.1 | Intervento 5.1 |
|---|---|---|---|
| Registro centrale delle fonti | sì | `data/sources/registry.json`, schema `aeternum-sources/1`, 18 fonti, licenze con prove testuali, workflow di revisione con revisori umani | campi bibliografici facoltativi; URL obbligatorio solo per fonti digitali |
| Classificazione delle licenze | sì | 4 stati (`verified_compatible`, `verified_incompatible`, `pending_review`, `unknown`), 5 livelli di licenza | nessuna modifica; documento dedicato ai dati storici |
| Provenienza dei valori di gioco | sì | `data/provenance/**`, schema `aeternum-provenance/1`: `kind` attested / interpretation / estimate / design_choice / unknown, confidenza high / medium / low, alternative, motivazione, distribuzione | confidenza `insufficient`; campo `research` verso il livello di ricerca |
| Categorie della Fase 4.5 | sì | `DataOrigin` in `src/world/scenario.cpp`: Dato documentato, Ricostruzione, Approssimazione dichiarata, Contenuto originale AETERNUM, Informazione sconosciuta, derivate da `kind` | conservate; le 8 categorie di ricerca le dettagliano a monte con una tabella di compatibilità controllata |
| Dataset storico 1444 | sì | `data/history/1444`: 304 entità, stati di revisione, `owner`/`controller`/`local_authority`/`claims`, 18 lacune, 922 voci Wikipedia citate per revisione, opere Cambridge dichiarate non consultate | non toccato; collegato alla nuova metodologia in [../history.md](../history.md) |
| Livello di ricerca storica (fonte → affermazione → entità) | no | — | nuovo: schema `aeternum-research/1`, `src/sources/research.*` |
| Metodologia scritta | parziale | regole sparse in `docs/data-sources-and-licensing.md` e `docs/history.md` | `docs/history/HISTORICAL_METHODOLOGY.md` |
| Inventario delle risorse per area | no | solo le opere Cambridge in `regions.json` | `docs/history/HISTORICAL_SOURCES_REGISTER.md` |

Dati di riferimento rilevati:

- `world_1444`: 2.934 province, 1.717 con proprietario, **1.217 senza proprietario** (la base della classificazione rinviata alla 5.2);
- `italia_1492`: invariato;
- `data/history/research/`: assente prima della fase, ancora senza file dopo.

## C. Architettura e documentazione preesistente

La catena tecnica risultante:

```
data/sources/registry.json              fonti           (esteso)
data/history/research/*.json            affermazioni + entità storiche (nuovo, vuoto)
data/provenance/**/*.json               valori di gioco (campo research[] nuovo, facoltativo)
src/world/scenario.cpp                  categorie 4.5 mostrate al giocatore (invariato)
```

Tutto il codice nuovo è nella libreria `aeternum_sources` (`src/sources/`), già usata da `aeternum_validate`. Nessun file di `src/sim/`, `src/world/`, `src/game/` o `src/app/` è stato modificato dalla fase.

Documenti preesistenti aggiornati solo dove il comportamento è cambiato:

- [../data-sources-and-licensing.md](../data-sources-and-licensing.md): URL non obbligatorio per fonti a stampa e d'archivio, rimando ai nuovi campi, livello `insufficient`, paragrafo sul livello di ricerca;
- [../history.md](../history.md): rimando alla metodologia; il dataset 1444 resta il primo strato.

## D. Principi

[../history/HISTORICAL_METHODOLOGY.md](../history/HISTORICAL_METHODOLOGY.md) §1–§2: nessuna invenzione presentata come storia; 8 categorie epistemiche distinte; nessun modello statale eurocentrico (15 forme di autorità, non solo Stati); contesto temporale con 5 date distinte; territorialità non esclusiva; controversie documentate e non risolte per conteggio; controlli automatici che provano la completezza e non la verità; nessuna precedenza automatica delle fonti scritte europee.

Il principio «l'etichetta non dice più delle prove» è applicato dal validatore (`research.presented_as_fact`, `research.link_kind`).

## E. Classificazione delle fonti

Metodologia §3; registro §1.1. Quattro classi (`primary`, `secondary`, `institutional`, `support`) con 34 tipi in liste chiuse per classe. La tradizione orale registrata è fonte primaria; Wikipedia è fonte di supporto e punto di partenza. Nessuna gerarchia rigida: criteri di valutazione esplicitati.

## F. Registro delle fonti

Un solo registro macchina (`registry.json`). Campi nuovi: `source_class`, `source_type`, `medium`, `languages`, `edition`, `isbn`, `doi`, `content_updated_at`, `archive` (istituzione, fondo, serie, unità, segnatura), `limitations`, `supersedes`, `depends_on`. Controlli: cifra di controllo ISBN-10/13, forma del DOI, BCP-47, archivio con istituzione, riferimenti tra fonti esistenti, URL solo per il digitale. Le 18 voci esistenti sono invariate e passano.

Nessuna fonte nuova è stata aggiunta al registro: le risorse dell'inventario non sono state verificate abbastanza per entrarvi (§M).

## G. Modello di provenienza

[../history/HISTORICAL_PROVENANCE_SCHEMA.md](../history/HISTORICAL_PROVENANCE_SCHEMA.md). Ogni affermazione ha: id, sintesi, soggetto, tipo d'informazione (15 valori), categoria, periodo, area, province con grado di corrispondenza, relazione territoriale, fonti con localizzatore preciso, confidenza per aspetto, alternative, controversia, metodo, stato, importanza, storia delle revisioni, note.

## H. Confidenza e incertezza

Scala `high` / `medium` / `low` / `insufficient`, senza percentuali, separata dalla categoria; valori per aspetto (esistenza, localizzazione, cronologia, forma dell'autorità, estensione). Vincoli controllati: `unknown` solo `insufficient`; ipotesi al massimo `low`; `insufficient` mai verificato o approvato; avviso per confidenza `high` da fonti tutte dipendenti dalla stessa.

## I. Controversie

Alternative con fonti e metodo; ragioni, consenso, incognite, dipendenze bibliografiche; `disputed` richiede una controversia aperta; il consenso dichiarato richiede il testo. Le dipendenze tra fonti (`depends_on`) sono risolte fino alle radici: più copie della stessa fonte non contano come testimonianze indipendenti.

## J. Metodologia territoriale

12 relazioni territoriali, di cui 8 mai esclusive per natura; localizzazione e tipo di confine obbligatori; sovrapposizioni con altre entità; province tecniche citate con `exact` / `partial` / `approximate` / `uncertain`, mai `exact` per aree regionali o ignote; province verificate contro `world_1444`.

## K. Nomi ed endonimi

7 tipi di nome; lingua BCP-47 obbligatoria per i nomi storici; motivazione obbligatoria per i nomi di convenzione; significato ammesso solo con fonti (nessuna etimologia inventata); regole sui nomi offensivi.

## L. Licenze e redistribuzione

[../history/HISTORICAL_DATA_LICENSES.md](../history/HISTORICAL_DATA_LICENSES.md): consultazione, uso di informazioni, incorporazione di materiale; 9 categorie di licenza con ciò che permettono; licenza sconosciuta = nessuna incorporazione; materiale incorporato solo da fonti `verified_compatible` (controllato). Nessun materiale storico è stato incorporato nella fase.

## M. Risorse regionali

[../history/HISTORICAL_SOURCES_REGISTER.md](../history/HISTORICAL_SOURCES_REGISTER.md) §3: inventario preliminare per le 13 aree richieste, con tipo, copertura, pertinenza per il 1444, limiti, uso previsto e licenza; risorse trasversali (Seshat, Glottolog, WALS, D-PLACE, WHG, OpenHistoricalMap).

Distinzione tra verificato e individuato:

| Stato | Numero | Significato |
|---|---|---|
| Licenza letta negli estratti di ricerca web (**W**) | 22 voci (23 opere o risorse) della tabella §4 di HISTORICAL_DATA_LICENSES.md | condizioni d'uso trovate; **termini integrali non letti**; da confermare |
| Individuate (**I**) | le altre opere e istituzioni | esistenza e dati di base; non consultate |
| Verificate con termini integrali e approvate | 0 | nessuna risorsa nuova approvata |

Risultato rilevante: la pagina attuale di Seshat indica **CC BY-NC-SA** per i dati pubblici, mentre il registro riporta CC BY-SA 4.0 (`pending_review`). Lo stato nel registro non è stato cambiato: è una riserva da decidere (§Q).

Risorse escluse dall'incorporazione per licenza: CHGIS, CBDB, D-PLACE, Te Ara, Schwartzberg/DSAL, AIATSIS, EAP, Codex Mendoza (Bodleian), Ming Shi-lu di Wade (nessuna licenza esplicita); restano consultabili.

## N. Schema tecnico

| File | Contenuto |
|---|---|
| `src/sources/research.hpp` | modello: categorie, stati, relazioni territoriali, affermazioni, entità, nomi, storia |
| `src/sources/research.cpp` | transizioni, `validate_research`, `compare_research_versions`, `validate_research_links` |
| `src/sources/parse.cpp` | lettura di `aeternum-research/1`, nuovi campi del registro, campo `research` della provenienza |
| `src/sources/model.hpp/.cpp` | `Confidence::Insufficient`, `SourceClass`, `Medium`, `ArchiveReference`, campi della fonte, `Claim::research` |
| `src/sources/validator.hpp/.cpp` | ISBN, DOI, BCP-47, tipi per classe, controlli bibliografici; caricamento di `data/history/research/` in `validate_repository` |

`aeternum_validate` carica i file di ricerca se esistono (oggi nessuno: «research: no files yet») e controlla i collegamenti dalla provenienza di gioco. Il formato dei salvataggi non è cambiato; la simulazione non legge questi dati.

## O. Test di validazione

Nuovo file `tests/test_historical_research_p51.cpp`, 22 test (`HistoricalResearch51.P51_01`–`P51_22`), tutti su dati **sintetici dichiarati** (titoli «SYNTHETIC TEST SOURCE», ISBN con cifra di controllo calcolata, prefisso DOI di test 10.5555).

| Test | Caso |
|---|---|
| P51_01 | fonte con metadati completi (ISBN valido, edizione, limiti) |
| P51_02 | fonte a stampa senza URL né identificativi, con riferimenti cartacei; archivio con segnatura; archivio senza istituzione rifiutato |
| P51_03 | fonte digitale: URL obbligatorio, DOI e lingua validati |
| P51_04 | fonte senza licenza verificabile: consultabile, ma il materiale incorporato è rifiutato |
| P51_05 | affermazione collegata a una fonte valida |
| P51_06 | affermazione senza fonte: avviso in bozza, errore dopo |
| P51_07 | affermazione che cita un id inesistente |
| P51_08 | periodo preciso; precisione incoerente rifiutata |
| P51_09 | periodo incerto con limiti earliest/latest; limiti incoerenti rifiutati |
| P51_10 | più fonti; fonti dipendenti segnalate come non indipendenti |
| P51_11 | affermazione controversa con alternative; consenso senza testo e disputa senza controversia rifiutati |
| P51_12 | confidenza insufficiente: mai verificata né approvata |
| P51_13 | ricostruzione su più province; corrispondenza forzata e provincia inesistente rifiutate |
| P51_14 | relazioni territoriali non esclusive e sovrapposte |
| P51_15 | fonte aggiornata: edizione superata segnalata |
| P51_16 | modifica di un'affermazione: storia conservata; sovrascrittura silenziosa, storia riscritta e cancellazione rifiutate |
| P51_17 | in più: un'approssimazione non diventa mai un dato documentato |
| P51_18 | in più: solo le persone verificano; le affermazioni importanti richiedono un secondo revisore |
| P51_19 | in più: nomi con lingua e motivazione; etimologia senza fonti rifiutata |
| P51_20 | in più: i valori di gioco devono concordare con la ricerca (categoria, stato, periodo, distribuzione) |
| P51_21 | in più: entità non statali accettate, forma sconosciuta rifiutata |
| P51_22 | in più: il repository non contiene ancora dati di ricerca |

I test 1–16 seguono l'ordine dei casi del §15 della richiesta.

Test esistente aggiornato: `Sources.CheckedInDataPassesValidation` conta una riga di riepilogo in più (7 → 8, la riga del livello di ricerca).

Risultati: vedi §O.1.

### O.1 Esecuzioni

Eseguite in sequenza, mai in parallelo, il 16 dicembre 2026, sul codice definitivo della fase.

| Esecuzione | Risultato |
|---|---|
| Build CI pulita (`--clean-first`), clang llvm-mingw con `-Werror` | riuscita; 0 avvisi nel codice del progetto (garantito da `-Werror`); gli avvisi delle dipendenze di terze parti non sono stati contati in questa esecuzione (registro troncato) |
| Suite CI completa | 1973 test, **1954 passati, 19 saltati, 0 falliti**, 0 disattivati (1519 s) |
| Build Release incrementale | riuscita, nessun avviso né errore nel codice del progetto |
| Suite Release completa | 1973 test, **1954 passati, 19 saltati, 0 falliti**, 0 disattivati (1522 s) |
| `aeternum_validate` (Release) | 0 errori, 1 avviso preesistente (`license.share_alike` di `flags_repository`); riepilogo «research: no files yet» |

Rispetto alla 4.9B (1951 test, 1932 passati): +22 test, tutti nuovi e passati; i test saltati sono 19 come nella 4.9B (l'elenco dei nomi non è stato confrontato riga per riga; nessuno dei 22 nuovi è saltato).

Checksum `aeternum_sim run` Release, seme 1444, identiche alla 4.9B:

| Scenario | Giorno 0 | Giorno 1 | Giorno 30 | Giorno 365 |
|---|---|---|---|---|
| world_1444 | d5b24f7e4a9fe56a | 9a530d9265590f75 | efdfc5e8af20cb39 | d78e97f8dc4c033c |
| demo_1444 | 4b31d1f10b5b4d7d | 699544a1ba8590e3 | 4a4d79aeb7a23a9d | eef664286291dbe4 |
| italia_1492 | 79acadd5bfd9eee0 | e40065deeb7dbd06 | 13398fcf7801c628 | 5e9e95669dfbdfd0 |

Nessun processo del gioco aperto al termine.

## P. File modificati

Codice:

- `src/sources/model.hpp`, `src/sources/model.cpp`
- `src/sources/parse.cpp`
- `src/sources/validator.hpp`, `src/sources/validator.cpp`
- `src/sources/research.hpp`, `src/sources/research.cpp` (nuovi)
- `src/CMakeLists.txt` (aggiunto `sources/research.cpp`)

Test:

- `tests/test_historical_research_p51.cpp` (nuovo), `tests/CMakeLists.txt`
- `tests/test_sources.cpp` (conteggio del riepilogo)

Documentazione:

- `docs/history/HISTORICAL_METHODOLOGY.md`, `docs/history/HISTORICAL_SOURCES_REGISTER.md`, `docs/history/HISTORICAL_PROVENANCE_SCHEMA.md`, `docs/history/HISTORICAL_DATA_LICENSES.md` (nuovi)
- `docs/reports/PHASE_5_1_HISTORICAL_METHODOLOGY_REPORT.md` (questo)
- `docs/data-sources-and-licensing.md`, `docs/history.md`, `ROADMAP.md`

Non modificati: `src/sim/`, assegnazioni territoriali di `world_1444` e `italia_1492`, regole economiche, militari e diplomatiche, formato dei salvataggi, salvataggi personali, `data/sources/registry.json`, `data/provenance/`. Nessun commit, push o cambio di branch.

## Q. Riserve

| Id | Riserva | Conseguenza |
|---|---|---|
| R-5.1-1 | Le licenze dell'inventario derivano da estratti di ricerca web, non dai termini integrali | nessuna risorsa nuova può entrare nel registro senza lettura e citazione dei termini |
| R-5.1-2 | Seshat: la pagina attuale indica CC BY-NC-SA, il registro CC BY-SA 4.0 | decidere se correggere la voce (probabile `verified_incompatible` per l'incorporazione) |
| R-5.1-3 | `compare_research_versions` è testata ma non collegata a un controllo su git in CI | la sovrascrittura silenziosa è impedita solo se qualcuno esegue il confronto |
| R-5.1-4 | La regola «una fonte solo di supporto non supera la confidenza `medium`» è metodologica, non automatica | la applica il revisore |
| R-5.1-5 | Date prima dell'anno 1 non supportate dallo schema | da estendere se servono cronologie antiche |
| R-5.1-6 | Inventario sbilanciato verso opere in inglese; risorse in altre lingue indicate soprattutto come istituzioni | da completare con revisori competenti nelle lingue delle aree |
| R-5.1-7 | Nessuna opera dell'inventario è stata consultata nel contenuto | l'inventario pianifica la ricerca, non la sostituisce |
| R-4.3-4 | Prove manuali del proprietario (dalla Priorità 3) | restano rinviate alla fine della macrofase |

## R. Limiti della fase

- Nessuna classificazione delle 1.217 province senza proprietario.
- Nessuna nuova organizzazione politica, comunità o assegnazione territoriale; nessun file in `data/history/research/`.
- Il dataset 1444 non è stato convertito al nuovo schema.
- Nessun dataset scaricato o importato.
- I controlli automatici verificano forma e coerenza, non la verità storica.

## S. Giudizio finale

La Fase 5.1 è **completata** nei limiti dichiarati, **in attesa della revisione del proprietario.**

- La metodologia, il registro, lo schema di provenienza e il documento sulle licenze esistono e sono coerenti con il codice.
- Il codice estende l'infrastruttura esistente senza duplicarla e senza toccare simulazione, salvataggi o assegnazioni territoriali; le checksum lo confermano.
- Le regole automatiche coprono i 16 casi richiesti più 6 aggiuntivi, su dati sintetici.
- Le risorse regionali sono **individuate**, non verificate: nessuna è stata approvata, importata o aggiunta al registro.

Non iniziate, come richiesto: la Fase 5.2, la classificazione delle 1.217 province, la ricostruzione di Stati e l'aggiunta di entità o assegnazioni al mondo di gioco.
