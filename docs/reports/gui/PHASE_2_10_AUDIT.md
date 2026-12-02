# Fase 2.10 — Heraldic Research, War Panel Optimization & Historical UI Refinement: audit

Stato all'inizio: `main` a `68796ca`, 372 voci in `git status` (lavoro delle fasi precedenti, conservato), gioco chiuso.
Binario Release della 2.9 copiato prima di ogni modifica (per le misure «prima»).

## 1. Araldica

| Domanda | Stato trovato |
|---|---|
| Stati con un simbolo | 112 su 300 (simbolo principale mostrato), 140 simboli in tutto |
| Tipi (principale) | 49 stemmi, 49 bandiere, 11 insegne, 3 sigilli |
| Verificati storicamente | **nessuno**: tutti `candidate`, rivisti da `assistant:claude` |
| Fonte e licenza | tutte con pagina Commons, licenza, URL; la fonte storica è citata solo per alcuni |
| Stato storico | 44 `RICOSTRUZIONE_DOCUMENTATA` (7 citano una fonte primaria), 68 `PERIODO_INCERTO` (sul principale) |
| Attribuzioni incomplete | 6 file senza autore su Commons (granada, foix_bearn, wurttemberg, polonia, ordine_teutonico, ramadanidi); 3 di questi sono CC BY o CC BY-SA, che **richiedono** un nome |
| Duplicati | 2 coppie di immagini identiche: Austria e Austria Anteriore (lo scudo asburgico), Bisanzio e Morea (l'insegna dei Paleologi), entrambe volute e motivate nel periodo del registro |
| Simboli condivisi | un elemento Wikidata (Q62623, Unione di Kalmar) per Norvegia, Svezia e Unione di Kalmar: viene dalla voce che il dataset storico cita per tutte e tre |
| Stati importanti senza simbolo | 188 in tutto; fra i 28 in guerra nel 1444, 19 (Ungheria, Confederazione, Zurigo, Etiopia, Adal, Mali, Timbuctù, Bornu, Bulala, Malwa, Bahmanidi, Vijayanagara, Mewar, Ming, Oirati, Đại Việt, Champa, Lan Na, Tarasco) |
| Ricerche fatte | per tutti l'infobox della voce citata; la ricerca su Commons solo per 46 dei 188 (142 mai cercati) |
| Revisione umana | nessun posto dove registrarla: lo stato storico `VERIFICATO_STORICAMENTE` esiste nel modello, nessun file di decisioni |

## 2. Scheda Guerra (pannello della nazione)

Misura col binario della 2.9 (Impero ottomano dopo 300 giorni, tre guerre, `bench`):
- disegno della pagina **1,83 ms** contro una misura di 0,38 ms: lo stesso layout costa cinque volte di più quando si
  disegna;
- causa: le azioni della scheda sono pulsanti con etichette lunghe (frasi intere), e `ui::button` le accorcia con
  `FontAtlas::ellipsize`, che toglieva una lettera alla volta e rimisurava ogni volta tutto il testo (**O(n²)** per
  pulsante, a ogni fotogramma);
- modello della scheda (dalla simulazione): per uno Stato grande ricostruirlo costa ~4,7 ms (negoziato 2,1, guerre e
  occupazioni 1,3, trono 1,2), il modello intero ~12,6 ms. La cache della 2.9 lo ricostruisce ~4 volte al secondo.
- pannello di guerra a sinistra: 0,77 ms.

## 3. Identificativi delle province nei messaggi

- I testi del log (`sim::LogEntry::text`) contengono gli id delle province (`srb_podunavski`, `tur_antalya`); li
  leggono i toast (`toast()`), l'anteprima dei messaggi, il registro e il pannello della nazione (righe come
  «Occupazioni: srb_branicevski», sezioni «Provincia <id>»).
- Nessun riferimento strutturato alla provincia nel messaggio: solo il testo. I nomi stanno in
  `world::ProvinceRecord::name`.
- Il testo non va cambiato nel log né nella casella dei messaggi.

## 4. Sottotitolo dell'assedio

`war_panel_model` dava «<fase> · avanzamento N%» e la colonna lo disegnava con `ui::label` (una riga, troncata). Fase e
avanzamento sono già nelle righe sotto, con la barra: il sottotitolo li ripeteva. Anche il titolo («Battaglia di Thua
Thiên-Huế») e le intestazioni dei lati («Confederazione elvetica (otto cantoni) · assedia») si troncavano.

## 5. Hardware

Una sola GPU (Intel UHD Graphics 770, driver 32.0.101.7084), un solo schermo 1920×1080 a densità 1: nessuna prova su
altra GPU né a densità 2 è possibile su questa macchina.

## 6. Rischi e strategia

| Rischio | Strategia |
|---|---|
| Dichiarare verifiche storiche non fatte | classi documentarie A–D calcolate dai campi del registro; revisione umana in un file a parte, vuoto finché una persona non decide |
| Sostituire parti di parole o parole italiane con nomi | solo parole intere `[a-z0-9_]` che coincidono con un id del mondo; verificate le omonimie con tutte le stringhe del codice |
| Una cache che mostra dati vecchi | per la scheda Guerra si corregge l'algoritmo (stesso risultato, provato), niente cache nuova |
| Accettare stemmi dubbi | stesse regole di revisione della pipeline (`review.js`), decisioni motivate, nessun asset senza licenza verificata |
