# Priorità 2 — Inventario delle nazioni

## 1. File

`scripts/heraldry/p2_inventory.js` → `artifacts/phase-p2-national-identity/inventory/`:
- `inventory.json` e `inventory.csv`: una riga per ciascuna delle 300 nazioni della campagna;
- `anomaly_candidates.json`: i candidati A–G;
- le copie `*_before_p2.*`: lo stato prima della fase.

**Chiave.** È l'id stabile dell'entità (`entity`, lo stesso di `data/history/1444` e del registro), mai il nome.

**Le colonne coprono la scheda chiesta dal brief:**

| Campo del brief | Colonna |
|---|---|
| ID | `id` (e `tag`, la sigla) |
| Nome | `name` |
| Nome storico | `historical_name`, il nome del record del dataset quando diverso |
| Regione | `area` (macro-area) e `region` (regione della campagna) |
| Entità politica | `polity` (forma raggruppata) e `type`, `government` |
| Periodo | `period`, `used`, `attested` |
| Tipo di simbolo | `primary_kind`, `insignia`, `symbol_kinds` |
| Asset attuale | `asset`, ed `emblem` (storico / originale AETERNUM / insegna provvisoria) |
| Fonte | `source`, `license` |
| Attendibilità | `class`, `class_reason`, `historical_status`, `design_type` |
| Revisione umana | `human_review`, `human_reviewer`; `assistant_proposal` a parte |
| Problemi | `problems` |
| Soluzione proposta | `proposed_solution` |

Altre colonne: `provinces_1444`, `at_war_1444`, `priority`, `missing_reason`, `original_asset`, `original_form`.

## 2. Per area geografica

Le aree sono quelle del brief, ricavate dalle regioni effettive della campagna.
- «Europa settentrionale» (Scandinavia e Baltico) è tenuta a parte.
- L'Italia sta con il Mediterraneo.
- Non ci sono nazioni dell'Oceania oltre la Micronesia e la Polinesia.

| Area | Nazioni | Simbolo storico | Emblema originale | Insegna provvisoria |
|---|---:|---:|---:|---:|
| Europa occidentale | 36 | 26 | 10 | 0 |
| Europa settentrionale | 10 | 7 | 3 | 0 |
| Europa centrale | 42 | 38 | 4 | 0 |
| Europa orientale | 14 | 8 | 6 | 0 |
| Balcani | 19 | 17 | 2 | 0 |
| Mediterraneo (Italia) | 21 | 21 | 0 | 0 |
| Medio Oriente | 19 | 6 | 13 | 0 |
| Nord Africa | 7 | 5 | 2 | 0 |
| Africa subsahariana | 38 | 0 | 38 | 0 |
| Asia centrale e Iran | 8 | 2 | 6 | 0 |
| Asia orientale | 13 | 2 | 11 | 0 |
| Asia meridionale | 24 | 4 | 20 | 0 |
| Sud-est asiatico | 25 | 4 | 21 | 0 |
| Oceania | 3 | 0 | 3 | 0 |
| Nord America | 1 | 0 | 1 | 0 |
| America centrale | 9 | 2 | 7 | 0 |
| Sud America | 11 | 0 | 11 | 0 |
| **Totale** | **300** | **142** | **158** | **0** |

## 3. Per forma politica

La forma decide la tradizione dei simboli, quindi la forma dell'emblema originale (`PHASE_P2_MISSING_EMBLEMS.md`).

| Forma | Nazioni |
|---|---:|
| regno | 89 |
| sultanato | 27 |
| ducato | 22 |
| contea (con marchesati, langraviato, marca) | 18 |
| principato (con despotati, elettorati, granprincipati) | 18 |
| signoria | 17 |
| principato ecclesiastico | 14 |
| confederazione | 13 |
| impero | 13 |
| città-Stato | 12 |
| potentato (chiefdom) | 12 |
| repubblica | 10 |
| khanato | 9 |
| teocrazia | 6 |
| beilicato | 4 |
| confederazione tribale | 4 |
| emirato | 3 |
| ordine militare | 3 |
| lega | 2 |
| unione personale | 1 |
| compagnia mercantile | 1 |
| colonia | 1 |
| shogunato | 1 |

## 4. Simboli (unità diversa dalle nazioni)

| | Simboli storici | Emblemi originali |
|---|---:|---:|
| stemmi | 85 | 18 (scudi) |
| bandiere e vessilli | 67 | 69 (vessilli e pennoni) |
| emblemi | 15 | 64 (insegne rotonde, su asta, tamga, mon) |
| sigilli | 3 | 7 |
| **totale** | **170** | **158** |

Un simbolo storico per nazione o più (28 nazioni ne hanno più d'uno); un solo emblema originale per nazione senza
simbolo storico. 328 file d'immagine, tutti diversi.
