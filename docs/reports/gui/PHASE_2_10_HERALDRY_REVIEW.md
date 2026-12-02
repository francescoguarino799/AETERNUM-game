# Fase 2.10 — revisione araldica

Che cosa c'è nel registro, quanto è documentato, che cosa ha dato la ricerca sugli Stati senza simbolo e come una persona
può approvare o rifiutare un simbolo. Revisore delle decisioni di questa fase: `assistant:claude`, dalle descrizioni dei
file su Wikimedia Commons, il 10 novembre 2026. **Nessun simbolo è verificato storicamente: nessuna persona ha ancora
rivisto il registro.**

## 1. Inventario

`node scripts/heraldry/review_inventory.js . --out=artifacts/phase-2.10/heraldry` scrive:

- `data/heraldry/review_inventory.json` e `.csv` (aggiornabili: si rigenerano dal registro). Una riga per simbolo:
  entità, sigla, Stato in guerra nel 1444, province, gruppo di priorità, file, tipo, ruolo, principale o no, autore, file
  d'origine e URL, licenza, condividi allo stesso modo, modifiche (miniatura PNG/JPEG di Commons, nessun ritocco),
  periodo, anni d'uso o di attestazione, fonti citate, certezza, stato storico, classe A–D col motivo, decisione umana;
- `artifacts/phase-2.10/heraldry/review.html`: la pagina per chi rivede, con le miniature in fogli di contatto per
  gruppo di priorità, la classe, il link al file di Commons, i doppioni, gli elementi Wikidata condivisi e gli Stati
  mancanti con il motivo.

| | Prima (inizio fase) | Dopo |
|---|---:|---:|
| Nazioni con un simbolo mostrato | 112 | **127** (106 dello Stato, 21 solo della casa regnante) |
| Immagini | 140 | **155** |
| Nazioni senza simbolo | 188 | **173** |
| Senza simbolo e mai cercate su Commons | 142 | **0** |
| File senza autore indicato | 6 | 0 (primo caricatore, dichiarato come tale) |
| Verificati da una persona | 0 | 0 |

### Classi documentarie (calcolate, non giudicate)

| Classe | Regola | Tutti i simboli | Simbolo principale |
|---|---|---:|---:|
| A — verificato da fonte | ricostruzione documentata, fonte primaria citata, periodo d'uso che comprende il 1444 | 2 | 2 |
| B — documentato, da confermare | ricostruzione documentata, fonte secondaria o periodo non dichiarato | 51 | 46 |
| C — attribuzione incerta | periodo incerto, fonte d'epoca nominata (stemmario, carta nautica) | 11 | 10 |
| D — non verificato | periodo incerto, solo la descrizione del file | 91 | 69 |

La classe dice che cosa documenta il file, non se il simbolo è giusto. Prima della fase: A 2, B 47, C 11, D 80.

### Doppioni, elementi condivisi, autori

| Caso | Esito |
|---|---|
| Austria e Austria Anteriore: la stessa immagine (lo scudo asburgico) | voluto: terre della stessa casa; resta, con l'avviso del controllo |
| Bisanzio e Morea: la stessa immagine (l'insegna dei Paleologi) | voluto: il despotato è un appannaggio dei Paleologi; resta |
| Q62623 (Unione di Kalmar) per Norvegia, Svezia e Unione di Kalmar | viene dal dataset storico, che cita la voce «Kalmar Union» per tutte e tre. Nessuno stemma sbagliato ne deriva: la Svezia ha le armi dello stemmario di Gelre trovate con una ricerca mirata, la Norvegia non ha simbolo. Resta come riserva sul dataset |
| Lega di Alessio: la bandiera di Scanderbeg trovata dalla ricerca | è già il simbolo dei Castriota (`kastrioti`) e la Lega non è una nazione della campagna: scartata, nessun nuovo doppione |
| 6 file senza autore nella descrizione (granada, foix_bearn, wurttemberg, polonia, ordine_teutonico, ramadanidi) e 6 dei nuovi (armagnac, desmond, clanricarde, gheldria, strasburgo, atene) | `scripts/heraldry/uploaders.js` legge su Commons il primo caricamento; per le regole di Commons chi carica un «own work» ne è l'autore. `ATTRIBUTION.md` scrive «<nome> (caricatore su Commons; nessun autore indicato nella descrizione)». Le licenze CC BY e CC BY-SA hanno così un nome da accreditare |

## 2. La ricerca sugli Stati senza simbolo

`scripts/heraldry/search.js`, quattro ricerche per Stato (bandiera, stemma, Atlante catalano, stendardo medievale), per
**tutti** i 145 Stati senza simbolo che non erano mai stati cercati (i 142 dell'audit più 3 rimasti fuori dall'elenco).
In ordine di priorità: grandi potenze e dinastie europee, poi Africa, Asia, Americhe e Oceania. 1.866 file trovati;
`scripts/heraldry/triage.js` ha tenuto quelli che per nome possono essere un simbolo. Ogni file pertinente è stato deciso
in `scripts/heraldry/review.js` (blocco `S210`) con le regole di sempre:

- si accetta un simbolo **isolabile**, con **licenza libera**, il cui file dichiari un periodo che comprende il 1444 o
  una fonte d'epoca; le armi di una casa nota senza data nel file si accettano con certezza bassa, come nella 2.8;
- si scarta con il motivo ciò che è successivo o anteriore e cambiato, moderno, ricostruito senza fonte, o non è un
  simbolo (fotografie, mappe, figure).

I file che non riguardano lo Stato (omonimi: persone, città moderne, organizzazioni) non sono elencati uno per uno.

| Esito | File |
|---|---:|
| Accettati | **15** |
| Scartati: periodo successivo | 65 |
| Scartati: ricostruzione senza fonte o dichiarata immaginaria | 43 |
| Scartati: simbolo moderno | 24 |
| Scartati: periodo anteriore o sovrano precedente | 16 |
| Scartati: non un simbolo isolabile | 10 |
| Scartati: altro (ramo diverso della casa, Stato diverso, formato GIF, doppione) | 13 |

### Accettati

| Stato | File | Tipo, ruolo | Certezza | Perché |
|---|---|---|---|---|
| Ferrara (Este) | Coat of arms of the House of Este (1431).svg | stemma, dinastia | media | armi estensi dal 1431 al 1452 |
| Rimini (Malatesta) | Stemma della famiglia Malatesta di Rimini.svg | stemma, dinastia | media | cita Rimondini, *L'araldica malatestiana* (1994), e Litta (1835) |
| Celje (Cilli) | Counts of Celje coat of arms (1-4).svg | stemma, dinastia | media | in uso da Federico II (conte dal 1435); cita *Celjski zbornik* (1990) e Tancik (1970) |
| Ducato dell'Arcipelago | Francesco I Crispo Coat of Arms.svg | stemma, Stato | media | armi dei duchi Crispo, 1383–1564 |
| Armagnac | Blason comte fr Armagnac.svg | stemma, Stato | bassa | armi dei conti, senza data nel file |
| Signoria delle Isole | Arms of the Lord of the Isles.svg | stemma, Stato | bassa | senza data nel file |
| Desmond | Blason famille ie Fitzgerald de Desmond.svg | stemma, dinastia | bassa | senza data nel file |
| Clanricarde | Blason famille ie Burke de Clanricard.svg | stemma, dinastia | bassa | senza data nel file |
| Regno di Mann | King of Mann (coat of arms, Armorial Wijnbergen).jpg | stemma, Stato | bassa | stemmario di Wijnbergen, fine XIII secolo: anteriore |
| Gheldria | Armoiries Gueldre.svg | stemma, Stato | bassa | senza data nel file |
| Meclemburgo | Mecklenburg Arms.svg | stemma, dinastia | bassa | senza data; derivato dallo stemma di un Land moderno |
| Strasburgo | FRA Strasbourg (lesser arms) COA.svg | stemma, Stato | bassa | cita Reiber, *Insignia Civitatis Argentoratensis* (1878) |
| Abbazia di San Gallo | Coa Abbey Saint Gall.svg | stemma, Stato | bassa | senza data nel file |
| Ducato d'Atene | Armoiries Famille Acciaiuoli.svg | stemma, dinastia | bassa | casa regnante nel 1444, senza data nel file |
| Cavalieri di Rodi | Flag of the Order of St. John (various).svg | bandiera, Stato | bassa | croce bianca in campo rosso; il file è la bandiera attuale dell'Ordine con lo stesso disegno |

Esclusi pur con un candidato plausibile: la **Serbia** (stemma del Despotato nello stemmario Wernigeroder, 1486–1492:
il file è un GIF, che il gioco non legge; da riprendere con una conversione documentata) e la **Lega di Alessio**
(doppione dei Castriota).

### Stati in guerra nel 1444

Restano senza simbolo 19 dei 28: Ungheria, Confederazione, Zurigo, Etiopia, Adal, Mali, Timbuctù, Bornu, Bulala, Malwa,
Bahmanidi, Vijayanagara, Mewar, Ming, Oirati, Đại Việt, Champa, Lan Na, Tarasco. Tutti cercati (fase 2.8 e 2.9): i
candidati erano successivi, moderni o ricostruzioni senza fonte. Una ricerca in fonti non su Commons (stemmari digitalizzati,
musei con diritti per oggetto) è il passo successivo; Met Open Access ed Europeana non sono stati interrogati in questa
fase.

### Che cosa dicono i 173 senza simbolo

| Motivo registrato | Nazioni |
|---|---:|
| cercato: candidati scartati con motivo | 101 |
| cercato: nessun simbolo isolabile fra i risultati | 72 |

## 3. Revisione umana

Stati: verificato da fonte (classe A–D, calcolata) · proposta (`candidate`, da `review.js`) · in attesa di revisione
umana (ogni simbolo senza decisione) · approvato dal maintainer · respinto. Le ultime due stanno solo in
`data/heraldry/human_review.json`, che oggi è vuoto.

Per approvare o respingere, una persona:

1. apre `artifacts/phase-2.10/heraldry/review.html` (o `data/heraldry/review_inventory.csv`), guarda l'immagine, il file
   su Commons e le fonti citate;
2. aggiunge in `data/heraldry/human_review.json`:
   ```json
   { "entity": "ferrara", "file": "Coat of arms of the House of Este (1431).svg", "decision": "approved",
     "reviewer": "person:Nome Cognome", "date": "2026-11-12", "note": "confrontato con ..." }
   ```
   (`file`: il nome su Commons, con o senza `File:`, o il percorso del registro; `decision`: `approved` o `rejected`, con
   `note` come motivo; `reviewer`: `person:` o `github:`);
3. esegue `node scripts/heraldry/build.js .`, `node scripts/heraldry/build.js . --offline --check`,
   `aeternum_heraldry check --report` e `node scripts/heraldry/review_inventory.js . --out=…`.

Approvato → `verified` e `VERIFICATO_STORICAMENTE`, revisore e data nel registro, classe A. Respinto → il simbolo esce
dal registro e va fra gli scartati con «rifiutato da <revisore>: <motivo>». Una decisione firmata da un assistente è
ignorata e segnalata. Provato su un campione separato (`build/heraldry/sample`, file di prova nella cartella temporanea):
un'approvazione `github:` con il titolo di Commons, un rifiuto `person:`, una decisione `assistant:claude` ignorata; il
registro reale non è stato toccato.

## 4. Verifiche

- `node scripts/heraldry/build.js . --offline --check`: «3 files identical (304 records)».
- `aeternum_heraldry check --report`: 0 errori, 3 avvisi (i due doppioni voluti, l'elemento Wikidata condiviso).
- `HeraldryReview.EverySymbolShownHasItsFileItsLicenceAndANameToCredit`: 127 mostrati, 155 simboli, file presenti,
  licenza, origine e autore per ognuno, nessuno verificato, doppioni solo nelle due coppie motivate.
- Nel gioco: `heraldry inventory` (script `s210_integration.txt`) carica tutti i simboli mostrati come texture.

## 5. Limiti

- Decisioni dell'assistente sulle descrizioni dei file, non su stemmari o sigilli originali; le fonti nominate non sono
  state consultate.
- 11 dei 15 nuovi hanno certezza bassa (classe D): sono raffigurazioni senza data o anteriori.
- Le immagini sono disegni moderni su Commons. Met Open Access ed Europeana non sono stati interrogati.
