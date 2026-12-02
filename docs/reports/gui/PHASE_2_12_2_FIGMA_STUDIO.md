# Fase 2.12.2 — Figma Heraldry Studio

30 novembre 2026. Parte della fase 2.12.2 ([PHASE_2_12_2_REPORT.md](PHASE_2_12_2_REPORT.md), § 15).
**Esito di questa parte: COMPLETATA CON RISERVE**: lo studio esiste e il primo gruppo è nel gioco, ma i limiti del piano
Starter di Figma hanno fermato il lavoro dopo 3 nazioni (§ 9).

## 1. Verifica del server MCP di Figma

Il connettore Figma di claude.ai è attivo, con l'account del piano **Starter**. Gli strumenti usati sono quelli
realmente esposti dal server:

| Strumento | Uso | Esito |
|---|---|---|
| `whoami`, `create_new_file`, `create_session` | file e sessione | riusciti |
| `use_figma` | pagine, design system, griglie, note di verdetto, ritagli | riuscito, fino al limite di chiamate |
| `generate_vector_illustration` | le direzioni di ogni stemma (tipo «icon», 480×560) | riuscito 7 volte, consuma crediti AI |
| `get_screenshot` | tavole di controllo | riuscito |
| `download_assets` | esportazione SVG e PNG | riuscito, ma con il contesto della tela (§ 6) |
| `upload_assets` | — | non usato: nessun file locale da portare in Figma |

Nessuno strumento è stato inventato. `generate_image` (raster) non è stato usato: gli stemmi devono restare vettoriali.

## 2. Il file

**«AETERNUM — HERALDRY STUDIO»**: https://www.figma.com/design/EM4CqJQNYx7jVZNrntKOFE

Il brief chiedeva nove pagine (00–08). Il piano Starter ne consente **3**: la creazione della quarta è fallita
(«The Starter plan only comes with 3 pages»), il file è stato riportato allo stato precedente e le aree sono diventate
frame dentro tre pagine:

| Pagina | Contenuto |
|---|---|
| `A — Design System & References` | frame «00 — Design System» (tinture, 4 componenti, regole di disegno ed esportazione) e «01 — Historical References» |
| `B — Heraldic Studio (concepts by region)` | «03 — Europe · Gruppo 1»: una riga per nazione con brief, blasonatura, fonti e le direzioni generate, ognuna con il verdetto scritto sulla tela |
| `C — Review & Export` | vuota: il limite di chiamate è arrivato prima (§ 9) |

## 3. Design system

Nel frame «00 — Design System»:

- **Tinture**: i sette smalti araldici in valori unici (rosso, azzurro, verde, nero, porpora, oro, argento) più il
  contorno bruno scuro. Tutte le direzioni li usano: niente sfumature, ombre, 3D.
- **Componenti riusabili**: `Forma/Scudo sannitico antico` (3:44), `Forma/Rotella` (3:51), `Forma/Drappo` (3:58),
  `Forma/Sigillo` (3:66).
- **Regole di disegno**: una figura che riempie il campo, leggibile a 24 px, contorno deciso, nessun testo, nessun
  elemento moderno (corone, cimieri, sostegni) se la fonte non li dà.
- **Regole di esportazione**: SVG e PNG trasparenti, ritagliati sul disegno, senza fondi opachi.

## 4. Brief e direzioni del gruppo 1

Il gruppo 1 comprende tre nazioni europee che prima avevano solo l'insegna provvisoria e che hanno una blasonatura
documentata. Ognuna ha due o più direzioni davvero diverse, e le scartate restano sulla tela con il loro motivo.

| Nazione | Blasonatura | Direzioni (nodo) | Scelta |
|---|---|---|---|
| Norvegia | di rosso al leone d'oro coronato, con un'ascia d'oro dalla lama d'argento | A (2:2) scartata, leone seduto e non araldico; B (5:2) scartata, stesso difetto; **C (5:132)** | C: rampante di profilo come negli armoriali, corona aperta medievale, ascia diritta |
| Slesia | d'oro all'aquila di nero con la mezzaluna trilobata e la croce patente d'argento | **A (5:25)**; B (5:49) scartata, artigli rossi assenti dalla fonte | A: la più leggibile in piccolo |
| Austria interna | di verde alla pantera d'argento cornata e armata di rosso, che getta fuoco (armi della Stiria) | **A (5:88)**; B (5:109) conservata come alternativa, resa gotica meno leggibile | A: silhouette più piena |

Per la Norvegia la terza direzione è stata necessaria perché le prime due avevano un'anatomia sbagliata. Il prompt
esatto di ogni scelta è nel registro (`generation_prompt`) e in `scripts/heraldry/review.js`.

L'Austria interna usa le armi della Stiria, il ducato principale con la residenza di Graz. È una scelta dichiarata nel
registro: non esiste un'arma unica dell'Austria interna.

## 5. Che cosa sono questi stemmi, e che cosa no

- **Sono** disegni nuovi, generati con l'AI di Figma, di armi che le fonti descrivono: sigilli e stemmari citati, con
  la voce e la revisione da cui la citazione è presa. Nel registro hanno `design_type: historical_reconstruction` e
  certezza bassa, quindi **classe C** finché una persona non li guarda.
- **Non sono** riproduzioni di documenti d'epoca. Non sono storicamente autentici in quanto immagini: lo è la loro
  blasonatura.
- Non sono `ai_original`: nessuno stemma è stato inventato. Gli originali AI restano 0.
- Il controllo del registro e un test rifiutano un disegno Figma dichiarato «ricostruzione documentata» o «verificato»
  senza la revisione di una persona.

## 6. Esportazione e pulizia

`download_assets` su un nodo annidato esporta anche ciò che c'è dietro: la tela `#F5F5F5`, il pannello della sezione
`#18251F` e lo slot `#ECE2C8`. Il PNG risulta opaco e l'SVG contiene tre rettangoli che non fanno parte del disegno. Il
tentativo di isolare il nodo in un clone si è fermato sul limite di chiamate.

Per questo la pulizia avviene in locale, con `scripts/heraldry/figma_export_clean.js`, e non tocca il disegno:

- **SVG**: toglie esattamente i 3 rettangoli di contesto e fallisce se non li trova tutti e tre.
- **PNG**:
  - riempie dal bordo il colore dello slot e lo rende trasparente, fermandosi al contorno dello scudo;
  - ricalcola l'alfa dei pixel sfumati del bordo rispetto al colore del contorno;
  - non tocca nessun pixel interno.
- **Entrambi**: ritaglia il disegno con 1 px di margine, e l'SVG riceve la stessa viewBox del PNG.

Le esportazioni grezze di Figma restano in `artifacts/phase-2.12.2/figma/raw_exports/`. Con lo script si rifanno i file
del gioco.

| File | Misura |
|---|---|
| `assets/heraldry/norvegia/coat_of_arms.{png,svg}` | 357×473 |
| `assets/heraldry/slesia/coat_of_arms.{png,svg}` | 337×465 |
| `assets/heraldry/austria_interna/coat_of_arms.{png,svg}` | 327×457 |

Sono cartelle nuove: nessuna immagine esistente è stata sovrascritta. `image_quality.js` non segnala problemi. Il
renderer del gioco non è stato modificato.

## 7. Registro

`review.js` contiene una decisione `figma` per ogni nazione. `build.js` la trasforma in una fonte con
`found_via: "figma_ai"` e questi campi:

| Campo | Contenuto |
|---|---|
| `design_type` | `historical_reconstruction` |
| `figma_file_url`, `figma_page`, `figma_frame`, `figma_node` | dove si trova il disegno nel file |
| `figma_alternatives` | le altre direzioni, con il verdetto |
| `generation_tool` | Figma AI, `generate_vector_illustration` (server MCP di Figma), tipo «icon», 480×560 |
| `generation_model` | «non dichiarato da Figma»: la strategia di generazione la sceglie il server |
| `generation_prompt`, `generation_date` | il prompt esatto e il 30 novembre 2026 |
| `design_rationale` | perché quella direzione, e le scelte che la fonte lascia aperte |
| `historical_sources` | fonte primaria citata e voce con revisione |
| `design_file`, `conversion` | l'SVG e la pulizia descritta al § 6 |
| `license`, `license_url`, `license_status` | Figma AI Terms (§ 8) |
| `human_review` | nessuna: stato «da verificare», 0 decisioni umane |

Nel gioco, la scheda «Simbolo» mostra la riga «Fonte» con frame e file di Figma e la riga «Origine dell'immagine» con la
dicitura «generato con l'AI di Figma e scelto fra più direzioni». `ATTRIBUTION.md` ha una voce per ciascuno.

## 8. Licenza

Dai Figma AI Terms (versione del 30 ottobre 2026):

- **sezione 2**: l'output appartiene al cliente;
- **nessuna** licenza commerciale esplicita, e nessun divieto;
- **sezione 6**: nessuna garanzia di unicità né di non violazione; la verifica dei diritti spetta al cliente;
- i termini d'uso prevedono una manleva, e c'è un'impostazione sull'uso dei contenuti per l'addestramento.

Non è stata assegnata nessuna licenza CC0 o di pubblico dominio. **Prima di una distribuzione commerciale serve una
revisione legale**, che resta aperta.

## 9. Limiti incontrati

| Limite del piano Starter | Effetto |
|---|---|
| 3 pagine per file | le 9 aree del brief sono frame dentro 3 pagine |
| Limite di chiamate al server MCP | raggiunto dopo il gruppo 1: nessun altro gruppo, pagina C vuota, nessun clone per un'esportazione senza contesto |
| Crediti AI | `generate_vector_illustration` li consuma; 7 generazioni fatte |

Per riprendere bisogna aspettare il rinnovo del limite oppure passare a un piano superiore. Si ripartirebbe dagli altri
gruppi europei con una blasonatura documentata (Provenza, Angiò, Nevers…) e dal popolamento della pagina C.

## 10. Prove

| Prova | Dove |
|---|---|
| Tavole dal file Figma | `artifacts/phase-2.12.2/figma/boards/`: design system, direzioni A/B del gruppo 1, direzione C della Norvegia, controllo dell'esportazione su fondo chiaro e scuro |
| Esportazioni grezze | `artifacts/phase-2.12.2/figma/raw_exports/` |
| Caricamento nel gioco | `artifacts/phase-2.12.2/scripts/s2122_figma_views.txt`: 142 simboli caricati, 0 falliti, 0 nazioni senza nulla da mostrare, `card check` dei titoli della barra uguale per la Norvegia |
| Schermate del gioco | `artifacts/phase-2.12.2/screens/heraldry/t_figma_0{1..4}_*.png`: nuova partita (Norvegia), barra e pannello, Slesia, Austria interna, viste dall'assistente; gli stemmi sono trasparenti sul fondo scuro e leggibili sulla mappa |

Nessuna persona ha ancora guardato questi stemmi: 0 decisioni umane.
