# Priorità 2 — Revisione umana

## 1. Stato

**Nessuna revisione umana è avvenuta in questa fase.** Tutti i 328 simboli del gioco sono `pending_review`:
- i 170 storici;
- i 158 emblemi originali.

`data/heraldry/human_review.json` è vuoto. Nessuna decisione è stata scritta né simulata. Il lavoro fatto prepara la
revisione, non la sostituisce.

Il brief chiedeva di realizzare finalmente la revisione umana. Una revisione umana la fa una persona: un assistente AI
non può farla né registrarla. Per questo l'esito della Priorità 2 è «con riserve» (`PHASE_P2_REPORT.md`).

## 2. Il sistema, recuperato e completato

| Elemento | Dove | Stato |
|---|---|---|
| stati `pending_review`, `approved`, `rejected`, `needs_research` | `data/heraldry/human_review.json` → `scripts/heraldry/build.js` | **esistente (fasi 2.10–2.11)**, invariato |
| solo una persona decide (`person:` o `github:`) | `build.js` ignora gli altri revisori e lo dice; `aeternum_heraldry check` rifiuta `verified` senza una persona | esistente |
| classe documentaria separata dalla decisione | classe A–D (e O per gli originali) da `review_inventory.js`; decisione da `human_review.json` | esistente; **classe O nuova** |
| proposte dell'assistente | `data/heraldry/review_proposals.json`, mostrate come proposte, mai contate come decisioni | esistente (24 proposte della 2.12) |
| decisioni sugli emblemi originali | `build.js` le applica dopo averli disegnati. «approved» vuol dire **accettato come emblema del gioco**: diventa `verified` ma **mai** `VERIFICATO_STORICAMENTE`; «rejected» lo toglie e torna l'insegna provvisoria | **nuovo** |
| pagina di revisione | `artifacts/phase-p2-national-identity/review/index.html` | **nuova** (sotto) |

## 3. La pagina di revisione

`scripts/heraldry/p2_review_page.js` → `artifacts/phase-p2-national-identity/review/index.html`.
- Si apre senza rete, dalla cartella del repository: le immagini sono in `assets/heraldry/`.
- Schermata di prova: `review/review_page_screenshot.png`.

**Ogni scheda mostra:**
- nazione, sigla, id, area, forma politica;
- l'immagine grande e alle due misure dell'interfaccia;
- tipo, ruolo, tipo d'insegna, se è principale;
- fonte con il collegamento alla pagina e fonti storiche citate;
- datazione (periodo, anni d'uso o di attestazione);
- per un originale, il concetto e il motivo dell'assenza di un simbolo storico;
- attendibilità (classe, stato storico, origine del disegno);
- licenza e condizioni, autore;
- problemi trovati dalle regole del rapporto;
- le alternative esaminate e scartate, con il motivo;
- la proposta dell'assistente, dichiarata come tale.

**Decisioni:**

| Decisione | Effetto |
|---|---|
| Approva | `approved` |
| Rifiuta | `rejected`; la nota è obbligatoria |
| Richiedi ricerca | `needs_research` |
| Mantieni provvisorio | nessuna decisione: resta `pending_review`, esportata a parte con la nota |

**Integrità:**
- nessuna decisione è preselezionata, nemmeno dove c'è una proposta;
- le scelte restano nel browser (localStorage) finché la persona non preme «Esporta»;
- l'esportazione rifiuta un revisore che non sia `person:` o `github:` e un rifiuto senza motivo;
- produce `human_review_export.json` nel formato di `human_review.json`, da copiare nel repository;
- poi `node scripts/heraldry/build.js . --offline` e `aeternum_heraldry check --report` applicano e controllano.

**Tastiera:** J/K scheda seguente o precedente, 1–4 decisione, N nota. Tab raggiunge ogni controllo, con il contorno di
focus visibile.

## 4. I pacchetti

18 pacchetti di al massimo 20 schede, nei cinque blocchi del brief (`review/packets.md`):

| Blocco | Schede | Pacchetti | Contenuto |
|---|---:|---:|---|
| 1 | 37 | 2 | le 21 grandi potenze (20 province o più) e i 16 Stati in guerra nel 1444 senza simbolo storico (ora con un originale) |
| 2 | 8 | 1 | gli altri Stati in guerra nel 1444 |
| 3 | 134 | 7 | gli altri simboli storici esistenti |
| 4 | 10 | 1 | ricostruzioni e disegni delle fasi 2.12–2.12.2: archivio (Ungheria), blasonature (Vallese, San Marino), Figma AI (Norvegia, Slesia, Austria interna), file indicati direttamente |
| 5 | 139 | 7 | gli emblemi originali delle nazioni che non sono già nei blocchi 1–2 |

## 5. Revisione residua (tutta)

| Che cosa | Quanti | Nota |
|---|---:|---|
| simboli storici in attesa | 170 | di cui 90 di classe D, i primi da guardare con il blocco 1 |
| emblemi originali in attesa | 158 | approvarli vuol dire accettarli come emblemi del gioco, non come storici |
| proposte dell'assistente da confermare o smentire | 24 | 9 di approvazione, 1 di rifiuto, 14 di ricerca (fase 2.12) |
| avvertenze aperte | 3 | duplicati Austria e Morea, Wikidata di Kalmar |
