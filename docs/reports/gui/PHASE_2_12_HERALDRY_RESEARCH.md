# Fase 2.12 — ricerca araldica e d'archivio

Ricerche del 27 novembre 2026. Ogni risposta degli archivi usata per una conclusione è conservata in
`artifacts/phase-2.12/sources/`. I diritti sono stati letti oggetto per oggetto, non per istituzione.

## 1. Archivi consultati

### e-codices, Schweizerisches Nationalmuseum, AG 2760 (stemmario di Zurigo, circa 1330–1345)

- **Esito**: usato.
- **Diritti**: contrassegno «Public Domain» sulla scheda; nel manifesto IIIF la licenza è CC0 1.0. È riutilizzabile
  senza restrizioni, anche commerciali.
- **Risultato**:
  - Ungheria (simbolo nuovo), ritagliata dall'originale;
  - manifesto e regione conservati.

### BSB / MDZ, Cgm 145 (stemmario di Konrad Grünenberg, circa 1480)

- **Esito**: usato come conferma.
- **Diritti**: Public Domain Mark nel manifesto.
- **Risultato**: immagini 43 (Ungheria, armi complete), 44 (Castiglia-León), 47 (Inghilterra: Francia moderna inquartata
  con l'Inghilterra). Conferme per le schede; nessuna immagine aggiunta al gioco.

### Library of Congress, Grünenberg (item 2021667759)

- **Esito**: non consultato.
- **Diritti**: non letti.
- **Risultato**: risposta 403 di Cloudflare a ogni richiesta automatica, conservata in `loc/`. Non è stato fatto alcun
  tentativo di aggirare il blocco. La stessa opera è stata letta dalla copia BSB.

### British Library, Harley MS 5860

- **Esito**: non pertinente.
- **Diritti**: —
- **Risultato**: dal catalogo risulta uno stemmario di famiglie inglesi del XVII secolo, senza riproduzione digitale.
  Non serve agli Stati del 1444.

### Europeana, ricerca «Wappen Ungarn»

- **Esito**: nessun candidato.
- **Diritti**: letti per risultato (PDM, CC0, CC BY-SA).
- **Risultato**: 118 risultati, tutti posteriori: carte del 1682–1683, rotolo austro-ungarico del 1900, privilegio del
  1548, stampa dell'Albertina senza data. Nessuno vicino al 1444.

### Metropolitan Museum (API v1.1)

- **Esito**: nessun candidato.
- **Diritti**: pubblico dominio (`isPublicDomain: true`).
- **Risultato**: due tughra di Solimano il Magnifico (38.149.1 e 38.149.2, circa 1555–60). Sono un secolo dopo il 1444
  e personali del sultano: non usati per l'Impero ottomano del 1444.

### Commons, ricerche della 2.10–2.11 ripetute per l'Europa

- **Esito**: nessun simbolo nuovo.
- **Diritti**: —
- **Risultato**: la Norvegia non compare nelle pagine 42–56 e 60–68 di Cgm 145. Le pagine 60–68 sono re fantastici
  «d'India». Le pagine 45 (Aragona/Napoli) e 46 (Boemia) sono di Stati che hanno già un simbolo.

## 2. Il caso Ungheria

- **Problema della 2.11**: lo stemmario di Zurigo era indicato come fonte, ma il ritaglio rettangolare comprendeva gli
  scudi vicini.
- **Soluzione**:
  - Nella pagina 2r (59724×6389 px), riga superiore, lo scudo è identificato dalla scritta **«VNGERN»**. Si trova fra
    «BEHAN» (Boemia) e «KÄRNDE» (Carinzia).
  - Lo scudo è inclinato, quindi un rettangolo prende parte degli scudi vicini.
  - È stato isolato lungo il contorno con `scripts/heraldry/archive_cutout.js`:
    - regione IIIF 5000,2200,1600,1300, larghezza 600 px;
    - riempimento dall'esterno sui pixel non d'inchiostro (luminanza ≥ 80);
    - chiusura morfologica di 4 px, per i tratti consumati del contorno;
    - contorno di 5 px riportato nello scudo;
    - fori interni riempiti.
  - Fuori dallo scudo il ritaglio è trasparente; i colori dell'archivio restano invariati.
  - Il ritaglio si rifà da `build.js` (cache offline) ed è identico byte per byte a quello ispezionato.
- **Immagini di controllo**:
  - `e-codices_AG2760/002r_region_4800-1800-2000-2000.jpg` (regione con gli scudi vicini);
  - `cutout_debug_open_outline.png` (prova senza chiusura: il riempimento entrava nello scudo);
  - `cutout_result_on_dark.png` (risultato su fondo scuro).
- **Classe**: C.
  - L'attribuzione al regno è certa.
  - Lo stemmario però è di oltre un secolo prima del 1444.
  - Le armi del regno nel 1444 uniscono le fasce d'Árpád alla doppia croce, qui assente.
- **Proposta**: `needs_research`. In alternativa, le armi complete di Cgm 145, immagine 43: circa 1480, posteriori ma più
  vicine al 1444.

## 3. Schede dei gruppi prioritari

Il gruppo **01_grandi_potenze** comprende gli Stati con almeno 20 province, quindi 17 simboli. Il gruppo
**02_stati_in_guerra_1444** comprende gli Stati in guerra nel 1444 con meno di 20 province, quindi 7 simboli. Ogni
simbolo compare una sola volta: in tutto 24 schede, i 23 simboli dei fogli della 2.11 più l'Ungheria.

Le schede complete hanno tutti i campi richiesti: fonte, istituzione, segnatura, posizione, URL, manifesto, datazioni,
autore, caricatore o digitalizzatore, licenza, riuso, modifiche, classe, proposta, motivazione, limiti e alternative. Si
trovano in:
- `artifacts/phase-2.12/heraldry/schede_gruppi_A_B.json`;
- `review.html`.

| Nazione | Simbolo | Ruolo | Classe | Proposta |
|---|---|---|---|---|
| Stato della Chiesa | coat_of_arms (principale) | Stato | B | approve |
| Dominio di Francesco Sforza nella Marca | coat_of_arms (principale) | casa regnante | B | approve |
| Corona di Castiglia | coat_of_arms (principale) | Stato | B | approve |
| Corona di Castiglia | flag (secondario) | Stato | D | needs_research |
| Regno di Portogallo | coat_of_arms (principale) | Stato | B | approve |
| Regno di Portogallo | flag (secondario) | Stato | B | needs_research |
| Regno di Francia | coat_of_arms (principale) | Stato | B | approve |
| Regno d'Inghilterra | flag (principale) | Stato | B | approve |
| Regno di Svezia | coat_of_arms (principale) | Stato | C | needs_research |
| Regno d'Ungheria | coat_of_arms (principale) | Stato | C | needs_research |
| Granducato di Lituania | flag (principale) | Stato | C | needs_research |
| Impero ottomano | flag (principale) | Stato | C | needs_research |
| Principato dei Castriota (Croia) | flag (principale) | Stato | D | needs_research |
| Principato dei Castriota (Croia) | coat_of_arms (secondario) | casa regnante | D | reject |
| Principato di Moldavia | flag (principale) | Stato | B | needs_research |
| Sultanato hafside | flag (principale) | Stato | D | needs_research |
| Sultanato mamelucco | flag (principale) | Stato | C | needs_research |
| Beilicato di Karaman | flag (principale) | Stato | C | needs_research |
| Confederazione Qara Qoyunlu | flag (principale) | Stato | D | needs_research |
| Impero timuride | emblem (principale) | Stato | A | approve |
| Impero di Vijayanagara | emblem (principale) | Stato | C | approve |
| Shogunato Ashikaga (Muromachi) | emblem (principale) | casa regnante | B | approve |
| Regno di Ayutthaya | flag (principale) | Stato | D | needs_research |
| Triplice Alleanza (Tenochtitlan, Texcoco, Tlacopan) | emblem (principale) | Stato | D | needs_research |

**Proposte**: 9 `approve`, 1 `reject`, 14 `needs_research`. Sono proposte dell'assistente, non decisioni: nessuna è
contata come approvazione.

Note per i casi più delicati, scritte per esteso nelle schede:
- **Lituania**: l'immagine mostra il Vytis, come la fonte citata. L'incoerenza è solo nella descrizione del file su
  Commons.
- **Castriota**: lo stemma di famiglia non ha alcuna fonte d'epoca. Il file è un disegno moderno senza bibliografia,
  quindi la proposta è `reject`.
- **Castiglia, Inghilterra**: le immagini 44 e 47 di Cgm 145 (circa 1480) mostrano le stesse armi per il regno.

## 4. Stati ancora senza simbolo

170 nazioni non hanno un simbolo:
- 69 senza alcun simbolo isolabile nei risultati;
- 101 con candidati scartati, ciascuno con il suo motivo.

Fra gli Stati in guerra nel 1444 ne mancano ancora 17: CON, ZUR, ETI, ADA, MAL, TIM, BON, BUL, MAW, BAH, MEW, MIN, OIR,
DAI, CHA, LAA, TAR.

Per molti di loro (Adal, Mali, Bornu, Bulala, Malwa, Mewar, Champa, Lan Na, Tarasco) non esiste un simbolo araldico in
senso europeo, e non ne viene inventato uno. L'espansione di questa fase è quindi di **un** simbolo: l'Ungheria. Ora le
nazioni con simbolo sono 130 e le immagini 158.

## 5. Che cosa è cambiato negli strumenti

- **Registro**: provenienza `found_via: "archive"` con i campi `institution`, `shelfmark`, `locator`, `iiif_manifest`,
  `rights_note`, `conversion`.
- **Controlli di `aeternum_heraldry check`**:
  - per un simbolo d'archivio sono obbligatori istituzione, segnatura, posizione, pagina e nota sui diritti;
  - per tutti gli altri resta obbligatorio il titolo Commons.
- **Licenze in `build.js`**: un'immagine d'archivio è accettata solo con licenza «Public domain» o «CC0».
- **Comando `aeternum_heraldry decode`**: decodifica i JPEG serviti da IIIF con stb, già nel progetto, senza nuove
  dipendenze.
- **Pannello**: per i simboli d'archivio mostra «Fonte: istituzione, segnatura — posizione» e la nota «immagine tratta
  dalla riproduzione dell'originale».
