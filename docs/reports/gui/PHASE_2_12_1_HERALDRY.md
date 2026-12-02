# Fase 2.12.1 — revisione araldica: chiusura della 2.12 e caso ungherese

## 1. Le 24 schede

Le schede sono state rigenerate dal registro aggiornato (`artifacts/phase-2.12.1/heraldry/schede_gruppi_A_B.json`).
Sono le stesse 24 della 2.12, per 21 nazioni: i gruppi `01_grandi_potenze` e `02_stati_in_guerra_1444`, ogni simbolo una
volta. Ogni scheda ha due campi nuovi:

- **`tipo_insegna`** con il suo motivo (§ 1 di [PHASE_2_12_1_FLAGS.md](PHASE_2_12_1_FLAGS.md)). Esempi:
  - la bandiera ottomana è una «bandiera attribuita dalle carte nautiche»;
  - quella lituana è un'«insegna di battaglia»;
  - quella inglese è uno «stendardo del sovrano».
- **`consultazione_fonte`**: dice se la fonte d'epoca è stata vista sull'originale oppure solo attraverso la descrizione
  del file.

| Consultazione | Schede |
|---|---:|
| Sull'originale (e-codices, AG 2760) | 1: Ungheria |
| Confronto con l'originale di un altro stemmario (BSB Cgm 145) | 2: Castiglia (stemma), Inghilterra (stendardo) |
| Solo la descrizione del file e la sua bibliografia | 21 |

### Verifiche sulle schede

| Verifica | Esito |
|---|---|
| Ogni simbolo è della nazione giusta | sì per tutte le 24: nessun omonimo, nessun simbolo di un'altra entità |
| Stato e dinastia separati | 3 schede hanno ruolo dinastico o di casa: Sforza nella Marca (armi Attendolo Sforza), Ashikaga (mon della casa), Castriota (armi di famiglia, proposta di rifiuto). Il ruolo è scritto nella scheda e nell'interfaccia («Arme della casa regnante») |
| Fonti migliori emerse | Ungheria: il confronto con Cgm 145 chiarisce perché quell'immagine non sostituisce lo scudo di Zurigo (§ 2) |
| Proposte cambiate | nessuna nel merito; aggiornata solo la nota dell'Ungheria |

### Proposte e decisioni

Le proposte dell'assistente, in `data/heraldry/review_proposals.json` (`proposed_by: assistant:claude`), restano:
- 9 da approvare;
- 1 da respingere;
- 14 da ricercare.

**Decisioni umane ricevute in questa fase: nessuna.** `data/heraldry/human_review.json` resta vuoto e tutti i 158 simboli
restano `pending_review`.

Il test `HeraldrySymbols.NoApprovalIsSimulated` controlla che:
- un simbolo verificato abbia una decisione di una persona (`person:` o `github:`, con un nome);
- l'assistente non figuri mai come revisore di un simbolo verificato;
- nessuna proposta dica «approved».

## 2. Revisione più semplice per il manutentore

`artifacts/phase-2.12.1/heraldry/review.html` ha una sezione nuova: **«Bandiera, stemma e insegne della stessa
nazione»** (71 nazioni: i gruppi prioritari e chi ha più di un simbolo). Ogni riga affianca in quattro colonne:
- bandiera;
- altre insegne su drappo;
- stemma;
- sigillo o emblema.

Per ogni immagine indica il tipo d'insegna, il ruolo, la classe, quale simbolo il gioco mostra, lo stato della
revisione umana e la proposta.

Restano:
- le schede complete e l'originale affiancato al ritaglio per le immagini d'archivio;
- i fogli di contatto;
- il modulo `decisioni_da_compilare.json`, con le istruzioni di [PHASE_2_12_HUMAN_REVIEW.md](PHASE_2_12_HUMAN_REVIEW.md).

## 3. Il caso ungherese, riaperto

| Fonte | Datazione | Che cosa mostra | Diritti |
|---|---|---|---|
| Zürcher Wappenrolle, Schweizerisches Nationalmuseum, AG 2760, 2r (e-codices) | circa 1330–1345 | lo scudo «VNGERN»: fasce d'Árpád, d'argento e di rosso; nessuna doppia croce | CC0 1.0 nel manifesto (ricontrollato il 30 novembre 2026) |
| Grünenberg, BSB Cgm 145, immagine 43 | circa 1480 | sotto la rubrica «Der küng von Vngarn», due scudi affiancati: le fasce e la doppia croce d'argento sul monte verde. Sopra entrambi un solo elmo con cimiero, intorno le insegne dell'**Ordine del Drago**. Fra i due scudi lo **scudetto del regno di «Wossin»** (la Bosnia: «gehört vnter den küng von vngarn»), un uccello nero in campo d'oro. Sotto, lo stemma di Buda («Ofen») | Public Domain Mark nel manifesto |

### Valutazione

- **Appartenenza**: entrambe le fonti sono del regno d'Ungheria. Lo scudo di Zurigo è identificato dalla scritta; le armi
  di Grünenberg dalla rubrica «Der küng von Vngarn».
- **Datazione e rapporto con il 1444**:
  - lo scudo di Zurigo è di oltre un secolo prima;
  - Grünenberg è di circa 36 anni dopo, quindi più vicino al 1444.
- **Doppia croce**: assente a Zurigo, presente in Grünenberg. Nel XV secolo le armi del regno uniscono i due elementi.
  Grünenberg li mostra come due scudi affiancati, non riuniti in uno.
- **Completezza e qualità**:
  - il ritaglio di Zurigo è completo e fedele: contorno intero, nessuna parte degli scudi vicini, colori invariati;
  - in Grünenberg le armi complete occupano due scudi, con un solo elmo e cimiero sopra entrambi e lo scudetto bosniaco
    fra loro. Un'immagine sola si otterrebbe in due modi:
    - componendo due ritagli: una costruzione del progetto, non il documento;
    - prendendo anche elmo, cimiero e scudo bosniaco: altri simboli, non quello del regno.
  - Un solo scudo di Grünenberg (le fasce, o la doppia croce) resta mezza arma, come quello di Zurigo.

**Correzione rispetto a una lettura precedente di questa fase**: lo scudetto centrale era stato preso per il corvo dei
Corvino (le armi personali di Mattia Corvino). La rubrica, ingrandita, dice che è il regno di «Wossin» sottoposto al re
d'Ungheria. Il corvo dei Corvino è su campo azzurro e porta un anello; qui l'uccello è nero su oro e senza anello. La
composizione quindi non è datata dal corvo. La conclusione non cambia, per i motivi sopra.
- **Ruolo**: lo scudo di Zurigo è registrato come stemma dello Stato, e così è usato.

### Decisione

**Nessuna sostituzione.** Lo scudo di Zurigo resta il simbolo, candidato di classe C, con la proposta `needs_research`.
La nota della proposta riporta il confronto. Un'immagine graficamente più completa non è una ragione storica per
sostituirlo. Le prove sono in `artifacts/phase-2.12/sources/` e `artifacts/phase-2.12.1/sources/bsb_Cgm145/`. La scelta
fra le due fonti, o la ricerca di una terza più vicina al 1444, resta a una persona.

Fonti vicine al 1444 non consultate:
- i sigilli di Vladislao I e di Ladislao il Postumo;
- il Codice Ingeram (1459, Vienna, Kunsthistorisches Museum).
