# Priorità 2 — Audit del patrimonio araldico

Fotografia dello stato **prima** di ogni intervento della Priorità 2 (2 dicembre 2026), misurata sui file del repository
e non ripresa dai rapporti precedenti. Copie dei dati di partenza in `artifacts/phase-p2-national-identity/inventory/`
(`*_before_p2.*`).

Ogni numero ha la sua unità:
- **nazioni**: le 300 della campagna `world_1444`;
- **simboli**: le voci del registro;
- **file d'immagine**.

Non si sommano fra loro.

## 1. Stato del repository

- Branch `main`, ultimo commit `68796ca`, nessun commit né push da allora.
- `git status`: 480 voci, tutte delle fasi precedenti e di P1, mai committate.

## 2. Che cosa c'è

| File | Ruolo |
|---|---|
| `data/heraldry/heraldry.json` | registro letto dal gioco, formato 2, generato da `scripts/heraldry/build.js` |
| `scripts/heraldry/review.js` | ogni decisione di accettazione o scarto, con il motivo |
| `data/heraldry/human_review.json` | le decisioni di una persona: **vuoto** |
| `data/heraldry/review_proposals.json` | 24 proposte dell'assistente (fase 2.12): 9 di approvazione, 1 di rifiuto, 14 di ricerca. Non sono decisioni |
| `data/heraldry/review_inventory.{json,csv}` | una riga per simbolo: classe A–D, stato della revisione umana |
| `assets/heraldry/<entità>/` | 144 cartelle, 171 immagini |
| `assets/heraldry/ATTRIBUTION.md`, `ASSETS_LICENSES.md` | attribuzioni e licenze |
| `src/heraldry/` | modello, controlli, CLI `aeternum_heraldry` |
| `src/game/emblems.*` | che cosa mostra l'interfaccia |
| `tests/test_heraldry*.cpp` | test della pipeline |

## 3. Riconciliazione con i rapporti precedenti

I numeri dei rapporti erano fotografie di fasi diverse. Lo stato verificato oggi:

| Misura | Oggi | Rapporti precedenti |
|---|---:|---|
| Nazioni della campagna | 300 | 300 (2.9 e seguenti) |
| Record nel registro | 304 | 4 entità del dataset non sono nazioni della campagna: `lega_alessio`, `grande_perm`, `langah_multan`, `mayapan` |
| Nazioni con un simbolo | **142** | 112 (2.9), 129 (2.11), 130 (2.12), 142 (2.12.2) |
| Nazioni senza simbolo (insegna provvisoria) | **158** | 188 (2.9), 171 (2.11), 170 (2.12), 158 (2.15) |
| Simboli delle nazioni della campagna | **170** | 157 (2.11), 170 (2.12.2) |
| Simboli in tutto il registro | 171 | il 171° è di `grande_perm`, fuori dalla campagna |
| File d'immagine distinti | 170 | — |
| Immagini distinte (contenuto) | 168 | 2 coppie identiche (sezione 5) |

Le differenze fra i rapporti vengono dagli Stati aggiunti fase per fase, non da errori di conteggio.

## 4. I 170 simboli delle nazioni della campagna

| Per tipo | | Per ruolo | |
|---|---:|---|---:|
| stemma | 85 | dello Stato | 140 |
| bandiera o vessillo | 67 | della casa regnante | 29 |
| emblema (tamga, mon, insegna) | 15 | del sovrano | 1 (Mantova, non principale) |
| sigillo | 3 | | |

| Origine dell'immagine | | Stato storico | |
|---|---:|---|---:|
| ricostruzione moderna (`historical_reconstruction`) | 164 | ricostruzione documentata | 58 |
| documento d'epoca (`historical`) | 6 | periodo incerto | 112 |
| originale AI (`ai_original`) | 0 | verificato storicamente | 0 |

| Canale | Simboli |
|---|---:|
| infobox della voce citata (Wikimedia Commons) | 118 |
| ricerca su Commons | 37 |
| file indicato direttamente (2.12.2) | 7 |
| Flags Repository → Commons | 2 |
| disegno del progetto da blasonatura (2.12.2) | 2 |
| Figma AI (2.12.2) | 3 |
| archivio IIIF (2.12) | 1 |

**Classe documentaria del simbolo principale** (142 nazioni): A 4, B 49, C 20, D 69.

**Revisione umana: 0 decisioni.** Tutti i 170 simboli sono `pending_review`.

## 5. Domande del brief, risposte misurate

| # | Domanda | Risposta |
|---|---|---|
| 1 | Simboli che esistono | 170 file, tutti presenti con le dimensioni e lo SHA-256 del registro (`aeternum_heraldry check`: 0 errori) |
| 2 | Caricati dal gioco | 142 su 142 nazioni con simbolo, 0 falliti (`heraldry inventory` nella partita, fase 2.12.2) |
| 3 | Assegnati a una nazione | 170 su 170: ogni simbolo sta in `assets/heraldry/<id>/` del suo record (controllo `heraldry.association`) |
| 4 | Duplicati | 2 coppie di immagini identiche: `austria` = `austria_anteriore` (Bindenschild asburgico), `bizantino` = `morea` (insegna dei Paleologi). Dichiarate e ammesse dal test |
| 5 | Con fonti documentate | 170 con almeno una fonte (pagina del file); 58 ricostruzioni documentate; classe A 4, B 54 |
| 6 | Ricostruzioni | 164 disegni moderni, di cui 5 del progetto (2 da blasonatura, 3 Figma AI) |
| 7 | Originali generati | 0 (`ai_original`); i 3 Figma sono ricostruzioni di blasonature documentate |
| 8 | In attesa di revisione | 170 |
| 9 | Nazioni senza emblema | 158 (insegna provvisoria disegnata dal codice) |
| 10 | Assegnazioni errate o non giustificate | **nessun errore dimostrato**; 3 casi da rivedere (sezione 6) |

## 6. Anomalie candidate

Trovate da regole meccaniche (`scripts/heraldry/p2_inventory.js`, file `anomaly_candidates.json`). Una regola indica dove
guardare, non decide. L'esito di ciascuna è in `PHASE_P2_ASSIGNMENT_FIXES.md`.

| Classe | Candidati | Regola |
|---|---:|---|
| A — assegnazione | 3 | lo stesso elemento Wikidata Q62623 per `unione_kalmar`, `svezia`, `norvegia` |
| B — periodo | 13 | periodo d'uso che non comprende il 1444, attestazione solo dal XVI secolo, o testo del periodo con anni successivi |
| C — fonte insufficiente | 69 | simbolo principale di classe D (solo la descrizione del file) |
| D — duplicato | 4 | le 2 coppie della sezione 5 |
| E — errore tecnico | 0 | — |
| F — simbolo mancante | 158 | nazioni con l'insegna provvisoria |
| G — qualità | 86 | bordi quasi bianchi o quasi neri, aree trasparenti, margini (da `image_quality.js`) |

## 7. Le nazioni senza simbolo, per area

| Area | Senza simbolo |
|---|---:|
| Africa subsahariana | 38 di 38 |
| Sud-est asiatico | 21 di 25 |
| Asia meridionale | 20 di 24 |
| Medio Oriente | 13 di 19 |
| Asia orientale | 11 di 13 |
| Sud America | 11 di 11 |
| Europa occidentale | 10 di 36 |
| America centrale | 7 di 9 |
| Europa orientale, Asia centrale e Iran | 6 ciascuna |
| Europa centrale | 4 |
| Europa settentrionale, Oceania | 3 ciascuna |
| Balcani, Nord Africa | 2 ciascuna |
| Nord America | 1 di 1 |

Fuori dall'Europa la mancanza è quasi totale. Non è un errore di ricerca: le fasi 2.8–2.12 hanno cercato ognuna di queste
nazioni e hanno scartato i candidati con il motivo (`rejected` di ogni record). Molti candidati erano:
- bandiere moderne;
- ricostruzioni dichiarate senza fonte («Flag of the Mali Empire»: XVII secolo);
- immagini dichiaratamente immaginarie («Flag of Ming Dynasty (fictitious)»).

## 8. Tipologie politiche

Dal campo `type` della campagna:

| Forma | Nazioni |
|---|---:|
| regno | 89 |
| sultanato | 27 |
| ducato | 22 |
| contea | 18 |
| principato | 18 |
| signoria | 17 |
| principato ecclesiastico | 14 |
| confederazione | 13 |
| impero | 13 |
| città-Stato | 12 |
| potentato (chiefdom) | 12 |
| repubblica | 10 |
| khanato | 9 |
| teocrazia | 6 |
| altre (beilicati, emirati, ordini militari, leghe, un'unione personale, una compagnia mercantile, una colonia, uno shogunato) | 31 |
