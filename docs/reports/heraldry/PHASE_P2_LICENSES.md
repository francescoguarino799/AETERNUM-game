# Priorità 2 — Licenze

## 1. I 170 simboli storici

Invariati in questa fase. Le licenze sono state lette dalla pagina di ogni file e rilette tutte, file per file, nella
fase 2.12.1 (`data/heraldry/license_recheck.json`):
- nessuna licenza non commerciale;
- nessuna senza opere derivate;
- nessuna che sia cambiata.

Distribuzione nel registro (`data/heraldry/report.json`, `by_license`):
- pubblico dominio;
- CC0;
- CC BY e CC BY-SA, nelle versioni 2.5, 3.0 e 4.0: la miniatura resta sotto la stessa licenza dove è richiesto;
- «Attribution».

Ogni file ha in `assets/heraldry/ATTRIBUTION.md` l'autore (o il primo caricatore dichiarato come tale), la fonte, la
licenza e la modifica fatta.

| Casi particolari | Licenza |
|---|---|
| Ungheria, archivio IIIF | pubblico dominio sulla scheda e-codices, CC0 nel manifesto, letti il 27 novembre 2026 |
| Vallese, San Marino, disegni del progetto | opera del progetto |
| Norvegia, Slesia, Austria interna, Figma AI | Figma AI Terms: l'output appartiene al cliente; nessuna licenza commerciale esplicita; **revisione legale da fare prima di una distribuzione commerciale**, invariato dalla 2.12.2 |

**Licenze non verificate: 0.** Il controllo `heraldry.license` rifiuta una licenza assente o non libera e dà 0 errori.

## 2. I 158 emblemi originali AETERNUM

| Domanda | Risposta |
|---|---|
| Materiale di terzi | nessuno: geometria scritta nel progetto (`scripts/heraldry/originals.js`), nessuna immagine, nessun font, nessun simbolo storico ripreso |
| Modello di immagini | nessuno |
| Licenza | **nessuna licenza propria assegnata d'ufficio** (né CC0 né pubblico dominio): seguono le condizioni del repository. Il repository ha `LICENSE` MIT, ma `ASSETS_LICENSES.md` tratta ogni asset per sé; non ho deciso io la licenza degli asset del progetto |
| Autore | il progetto AETERNUM; autore materiale delle regole: un assistente AI. La tutela d'autore di un'opera così prodotta non è certa in ogni ordinamento: lo dice il registro di ogni emblema (`license_status`) |
| Uso degli emblemi | non imitano simboli di Stati esistenti, né insegne protette |

**Decisione aperta (del proprietario del progetto, non mia):** assegnare agli emblemi originali e agli altri disegni del
progetto una licenza esplicita, per esempio CC0 o CC BY 4.0, prima della distribuzione.

## 3. File aggiornati

| File | Che cosa |
|---|---|
| `assets/heraldry/ATTRIBUTION.md` | rigenerato da `build.js`: una sezione per ogni emblema originale (origine, sorgente SVG, concetto, strumento, data, condizioni) e un paragrafo che dice che cosa sono |
| `ASSETS_LICENSES.md` | una riga per gli emblemi originali |
| `data/heraldry/heraldry.json` | `source.license_status` di ogni originale |

Nessun manifest di distribuzione esiste nel repository: non c'è niente da aggiornare oltre a questi.
