# Priorità 2 — Ricerca e verifica delle fonti

## 1. Che cosa è stato fatto, e che cosa no

**In questa fase non è stata fatta una nuova ricerca in archivi, musei o biblioteche, e nessun simbolo storico è stato
aggiunto.** Lo dico subito per non far credere il contrario.

Le ragioni:
- **Accesso alle collezioni.** Nella fase 2.15 l'API di ricerca del Metropolitan Museum ha risposto HTTP 410. Un
  tentativo con un User-Agent da browser è stato bloccato dalle regole della sessione come accesso non autorizzato, e non
  è stato ripetuto né aggirato (`docs/reports/gui/PHASE_2_15_REFERENCE_CATALOG.md`).
- **Natura dei fondi.** Le collezioni che rispondono (Rijksmuseum, e-codices) danno soprattutto carte e stemmari europei
  posteriori al 1444, cioè Stati che hanno già un simbolo. Per le 158 nazioni senza simbolo (sezione 3) le collezioni
  digitali con licenza libera documentano raramente un simbolo **dello Stato** nel 1444.
- **Rischio.** Una ricerca affrettata avrebbe prodotto attribuzioni deboli presentate come storiche, cioè proprio ciò che
  il brief vieta.

La fase ha quindi completato la copertura visiva con emblemi originali dichiarati (`PHASE_P2_MISSING_EMBLEMS.md`) e ha
lasciato la ricerca storica come lavoro aperto e ordinato (sezione 4).

## 2. Lo stato delle fonti dei 170 simboli storici

Fonti già registrate, misurate sul registro:

| Fonte dell'immagine | Simboli | Schede della fonte nel registro |
|---|---:|---|
| Wikimedia Commons (infobox, ricerca, file diretti, Flags Repository) | 164 | titolo e pagina del file, autore o primo caricatore, licenza letta dalla pagina, URL esatto della miniatura, istantanea della descrizione (`commons_snapshot.json`), data della revisione |
| archivio IIIF (e-codices, stemmario di Zurigo, Ungheria) | 1 | istituzione, segnatura, posizione nel documento, manifesto, condizioni d'uso lette sulla scheda, ritaglio documentato |
| disegni del progetto da blasonatura (Vallese, San Marino) | 2 | fonte della blasonatura con pagina, scelte del disegno, SVG |
| Figma AI da blasonatura (Norvegia, Slesia, Austria interna) | 3 | file Figma, nodo, prompt, alternative, condizioni d'uso dell'output |

Il registro distingue:
- l'autore dell'opera;
- l'autore della digitalizzazione o del disegno;
- l'istituzione che conserva il documento.

La distinzione è già in `ATTRIBUTION.md` dalla fase 2.12.

Le fonti storiche citate nelle descrizioni sono state esaminate su originali solo in pochi casi (fase 2.12):
- lo stemmario di Zurigo, e-codices;
- lo stemmario di Grünenberg, BSB Cgm 145;
- per Ungheria, Castiglia, Inghilterra.

Le altre fonti d'epoca nominate (stemmario di Gelre, Wernigeroder, *Libro del conoscimiento*, portolani) **non** sono
state consultate sull'originale. La classe documentaria lo riflette:

| Classe | Simboli |
|---|---:|
| A | 4 |
| B | 54 |
| C | 22 |
| D | 90 |

## 3. Coerenza cronologica

Ogni simbolo ha il periodo d'uso o di attestazione in EDTF, quando il testo lo dice. Il controllo avverte quando il
periodo non comprende il 1444. I 13 candidati di periodo dubbio sono stati esaminati uno per uno
(`PHASE_P2_ASSIGNMENT_FIXES.md`, sezione 3.B):
- **6 corretti così** (il periodo comprende il 1444, o la data è del disegno e non del simbolo);
- **7 mantenuti con il dubbio dichiarato** (fonte postuma: Kastrioti, Tlaxcala, Triplice Alleanza; ricostruzione di
  uno storico: Qara Qoyunlu; inizio non datato: Palatinato; data di ufficializzazione: Danimarca, Scozia).

Dove la fonte riguarda la casa regnante e non lo Stato, il ruolo è `dynastic` e la didascalia lo dice (24 nazioni).

## 4. La ricerca da fare, in ordine di priorità

| Priorità | Nazioni | Dove cercare (da verificare, non ancora consultato) |
|---|---|---|
| 1 | i 16 Stati in guerra nel 1444 senza simbolo storico: Confederazione svizzera, Etiopia, Adal, Mali, Tuareg di Timbuctu, Bornu, Bulala, Malwa, Bahmanidi, Mewar, Ming, Oirati, Dai Viet, Champa, Lan Na, Tarasco | cronache svizzere illustrate (Burgerbibliothek di Berna, e-codices); manoscritti etiopici (British Library, Bibliothèque nationale de France); sigilli e monete (collezioni numismatiche universitarie); per i Ming, i sigilli d'ufficio nei cataloghi museali |
| 2 | gli altri Stati senza simbolo con le collezioni più promettenti: le città e signorie europee (Provenza, Angiò, Nevers, Friburgo, Groninga, Frisia, Tre Leghe, Zeta, Gattilusi) | stemmari del XV secolo digitalizzati (BSB, e-codices, Gallica) |
| 3 | i 69 simboli principali di classe D | confronto della descrizione del file con la fonte che nomina |
| 4 | le tre avvertenze aperte | gli identificativi Wikidata di Kalmar, Svezia e Norvegia (dataset storico) |

Per ogni nuova fonte, la scheda richiesta dal brief c'è già nel modello del registro:
- istituzione, titolo, autore, data, segnatura;
- URL della scheda e dell'immagine;
- tipo di documento, diritti, data di consultazione;
- relazione con la nazione e validità per il 1444.

I campi sono `archive`, `historical_sources`, `used_*`, `attested_*`, `period`; si aggiunge con una decisione in
`scripts/heraldry/review.js` (`via: 'archive'`).

Quando un simbolo storico viene trovato e accettato, l'emblema originale di quella nazione sparisce da solo: `build.js`
disegna gli originali solo per le nazioni senza simbolo storico.
