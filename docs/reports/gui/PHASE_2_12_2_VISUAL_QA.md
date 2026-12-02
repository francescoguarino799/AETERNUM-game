# Fase 2.12.2 — verifica visiva

## 1. Galleria e fogli di contatto

| File | Contenuto |
|---|---|
| `artifacts/phase-2.12.2/heraldry/gallery.html` | le 300 nazioni per area (grandi potenze, Europa occidentale e centrale, Italia, Europa orientale, Balcani, Medio Oriente, Nord Africa, Africa subsahariana, Asia, Americhe, Oceania). Per ognuna: nome, simbolo (o anteprima dell'insegna provvisoria), tipologia, origine dell'immagine, fonte o motivazione, classe, coerenza, qualità, decisione, revisione umana. Un disegno originale avrebbe una scritta azzurra «disegno originale, non storico»; non ce ne sono |
| `heraldry/sheets/after_all.png` | tutte le 168 immagini del registro a 36×26 e 72×48, su fondo chiaro e scuro, con la cornice del gioco |
| `heraldry/sheets/before_arms_emblems_seals.png` | i 92 stemmi, emblemi e sigilli prima della fase |
| `heraldry/sheets/new_symbols.png` | le 9 immagini nuove |
| `heraldry/review/review.html` | la pagina di revisione per il manutentore, rigenerata |

## 2. Che cosa è stato controllato a vista

| Controllo | Esito |
|---|---|
| Uniformità del linguaggio grafico | I disegni di Commons hanno stili diversi (piatti, con gradiente, contorni diversi): una differenza di autori, non di contenuto. Non sono stati ridisegnati, per non intervenire su disegni documentati. I due disegni del progetto seguono le regole comuni (contorno scuro, smalti misurati, niente ombre né testo) e accanto agli altri non stonano |
| Duplicati accidentali | nessuno; 2 coppie motivate |
| Leggibilità | 6 immagini basse e 16 medie (elenco in [PHASE_2_12_2_HERALDRY_AUDIT.md](PHASE_2_12_2_HERALDRY_AUDIT.md)). Emblemi e sigilli scuri ora su piastrina chiara. Restano piccoli in miniatura il pennone anseatico, la grande arma di Borgogna e lo scudo dei Kosača sotto il cimiero |
| Proporzioni e deformazioni | nessuna deformazione: il gioco adatta conservando le proporzioni |
| Colori | quelli delle fonti. Nei disegni del progetto la tavolozza comune; a San Marino gli smalti sono quelli moderni, dichiarati |
| Coerenza geografica | nessuno scudo europeo dato a culture che non lo usavano. Mon, tamga, glifi e sigilli restano nella forma della loro tradizione |

## 3. Nel gioco

Le immagini sono state prodotte con `shots2122.sh` alle 4 dimensioni (1280×720 al 150 %, 1366×768 al 125 %, 1920×1080 al
100 %, 2560×1440 al 150 %) e a schermo intero. In tutto 93 PNG in `artifacts/phase-2.12.2/screens/`, con script senza
errori. Le viste `s2122_views` sono:
- San Marino giocato: nuovo gioco, barra, pannello;
- Zurigo e Monaco;
- il mon degli Ashikaga sulla piastrina, nel pannello della provincia e in quello dello Stato;
- la Norvegia con l'insegna provvisoria.

Riprese anche le viste della 2.12.1 (bandiere e insegne provvisorie) e della 2.12.

Aperte e controllate:

| Immagine | Esito |
|---|---|
| San Marino, nuovo gioco (1280×720) | lo scudo nell'elenco e nella scheda; didascalia «Stemma dello Stato · periodo incerto · candidato, certezza bassa — da verificare» |
| San Marino, barra e pannello (1600×900, prova) | scudo nella barra e nell'intestazione |
| Zurigo (2560×1440) | scudo nei pannelli della provincia e dello Stato; relazione con l'Austria nel pannello |
| Ashikaga, provincia (1366×768) e Stato (1600×900, prova) | il mon nero si legge sulla piastrina; prima era quasi invisibile |
| Norvegia | insegna provvisoria, come nella 2.12.1 |

Nelle altre immagini prodotte gli script non hanno errori, ma non sono state riaperte una per una: le viste della 2.12.1 e
della 2.12 riguardano parti già controllate nelle fasi precedenti.

## 4. Problemi aperti

- **Stile non uniforme** fra i file di Commons: una differenza di autori. Uniformarli vorrebbe dire ridisegnarli, e
  allora andrebbe deciso da una persona disegno per disegno.
- **Borgogna**: serve un file con il solo scudo.
- **Kosača**: il cimiero rimpicciolisce lo scudo.
- **Valacchia**: provenienza da verificare.
- **Triplice Alleanza**: una striscia di codice illeggibile in miniatura.
