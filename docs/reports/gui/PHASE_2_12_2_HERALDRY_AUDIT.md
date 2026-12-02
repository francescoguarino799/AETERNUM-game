# Fase 2.12.2 — audit degli stemmi esistenti

30 novembre 2026. La scheda di ogni nazione (300 righe) è in `data/heraldry/heraldry_audit.{json,md}`, generata da
`scripts/heraldry/heraldry_audit.js`. Quella di ogni immagine è nello stesso file, elenco `images`.

## 1. Come è stato fatto

Le immagini non sono state solo lette dal registro: sono state aperte e confrontate.

- **Fogli di contatto** di tutte le immagini, alla misura della barra (36×26) e del pannello (72×48), su fondo chiaro
  e scuro e con la cornice del gioco:
  - `artifacts/phase-2.12.1/heraldry/sheets/flags_light_dark.png` (67 bandiere);
  - `artifacts/phase-2.12.2/heraldry/sheets/before_arms_emblems_seals.png` (92 stemmi, emblemi e sigilli);
  - `after_all.png` (168 immagini dopo la fase);
  - `new_symbols.png` (le 9 nuove).
- **Misure con il decodificatore del gioco** (`scripts/heraldry/image_quality.js`): dimensioni, proporzioni,
  trasparenza, margini, bordo su fondo chiaro e scuro.
- **Annotazioni a vista** (`data/heraldry/visual_audit.json`): qualità, nota, decisione e motivo per ogni immagine con
  un difetto visibile. Tutte le altre sono di qualità alta o media già dalle misure.
- **Classe documentaria** (A–D) e coerenza storica, dal registro (`review_inventory.js`): A e B alta, C media, D bassa,
  nessun simbolo «non verificabile».

## 2. Risultati sulle 158 immagini di partenza

| Categoria del brief | Immagini | Note |
|---|---:|---|
| Storicamente documentati da fonti antiche (riproduzione di un documento d'epoca) | 6 | Ungheria (AG 2760), Man (Wijnbergen), Serbia (Wernigeroder), Valacchia, Riga (Siebmacher 1605), vessillo di Luwu (museo) |
| Ricostruiti da fonti (disegni moderni) | 152 | classi A–D secondo le fonti citate |
| Dinastici anziché statali | 24 nazioni con solo simboli della casa | il ruolo è dichiarato nel registro e nell'interfaccia («Arme della casa regnante»); nessuno presentato come stemma dello Stato |
| Moderni ma pertinenti | la maggior parte dei disegni moderni | stessa composizione delle fonti |
| Generici o generati senza fonti | 88 in classe D (solo la descrizione del file) | nessuno è un disegno casuale: tutti rappresentano un simbolo attestato o descritto, con certezza bassa; da rivedere da una persona |
| Graficamente incoerenti | stili diversi fra autori di Commons (piatto, con gradiente, contorno sottile o spesso) | non ridisegnati: si interverrebbe su disegni documentati (vedi le regole, § 3) |
| Duplicati | 2 coppie, entrambe motivate | Austria e Austria Anteriore; Bisanzio e Morea |
| Deformati | 0 | proporzioni della miniatura uguali all'originale di Commons entro il 2 % |
| Non correttamente attribuiti | 1 da verificare | Valacchia: su Commons la fonte indicata è Pinterest |
| Non caricati dal gioco | 0 | script `heraldry inventory`: 0 falliti |

### Qualità visiva (tutte le 167 immagini a fine fase)

| Qualità | Immagini |
|---|---:|
| Alta | 145 |
| Media | 16 |
| Bassa | 6 |

Le basse sono:
- Man: foto sgranata dello stemmario;
- Serbia: scansione sbiadita;
- Valacchia: scansione con scritte;
- pennone anseatico: una linea in piccolo;
- Tlaxcala: 120×290 px;
- Triplice Alleanza: striscia di un codice.

## 3. Decisioni

| Decisione | Immagini | Quali |
|---|---:|---|
| Conservare | 160 | ogni immagine documentata senza difetti correggibili, comprese le basse che sono documenti d'epoca (Man, Serbia) |
| Correggere | 5 | **fatto per 4**: i mon di Ashikaga e Ryūkyū e le tamga di Aq Qoyunlu e Ramadanidi, tratti neri su fondo trasparente quasi invisibili sul fondo scuro, ora su una piastrina chiara (immagine invariata; lo stesso vale per tutti gli emblemi e i sigilli). **Proposto per 1**: la grande arma di Borgogna (sostegni, cimiero, manto) va sostituita con il solo scudo, da cercare; lo stendardo con le stesse armi è già nel registro |
| Ridisegnare | 0 | nessun simbolo documentato è stato ridisegnato |
| Sostituire | 0 | nessuna sostituzione con un'immagine peggio documentata |
| Da ricercare | 2 | Valacchia (provenienza), Triplice Alleanza (un glifo isolabile) |

## 4. Nazioni senza simbolo

All'inizio erano 170, di cui 37 in Europa. Dopo la fase sono **161**: le 9 nuove sono tutte europee
([PHASE_2_12_2_HERALDRY.md](PHASE_2_12_2_HERALDRY.md)). Mostrano tutte l'insegna provvisoria; il perché, nazione per
nazione, è nella colonna «motivazione» di `heraldry_audit.md`.
