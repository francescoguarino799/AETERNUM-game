# P1 — C04: densità delle miniature degli eserciti

## 1. Causa

Due fatti, letti nel codice (`PHASE_P1_MAP_LEGIBILITY_AUDIT.md`, sezione 5):
- **Province diverse.** Le formazioni di province diverse non si confrontavano fra loro: in Europa centrale si
  sovrapponevano.
- **Nomi degli Stati.** Nessuna formazione evitava i nomi degli Stati. I nomi erano ridisegnati sopra le figure, ma fra
  lance e targhette si leggevano male.

## 2. Livelli di dettaglio

Già presenti prima di P1 e tenuti:

| Fascia (px per grado) | Disegno |
|---|---|
| < 5 (mondiale) | solo stendardi: uno per Stato e luogo, con la forza e «×N» |
| 5–7,5 | le figure sfumano negli stendardi |
| 7,5–9 (continentale, `Far`) | alfiere + 1 figura |
| 9–40 (regionale, `Mid`) | alfiere + 4 figure |
| ≥ 40 (ravvicinata, `Near`) | alfiere + 6 figure, nessuna aggregazione, il massimo dettaglio |

L'altezza di un uomo cresce con lo zoom (16–64 px). P1 aggiunge, sopra questi livelli, i passaggi della sezione 3, che
dipendono da ciò che c'è sullo schermo.

## 3. Passaggi nel fotogramma

Sono in `draw_armies_3d`, dopo le posizioni di ogni esercito e prima del disegno; le funzioni pure sono in
`game/map_legibility.*`.

### 3.1 Aggregazione (fuori dalla fascia ravvicinata)

`game::cluster_overlapping`:
- **Chi si unisce.** Le formazioni **dello stesso Stato** i cui riquadri (figure e targhetta) si toccano diventano un solo
  disegno: la formazione del più forte, con la somma degli uomini e «×N» sulla targhetta.
- **Chi guida.** Si guida per capo, non a catena: un esercito entra nel primo gruppo il cui capo tocca. Così un gruppo
  non si allunga oltre una formazione dal suo capo.
- **Chi resta solo.** Mai aggregati l'esercito selezionato, quelli in battaglia e quelli davanti a una città assediata.
- **Ordine.** L'ordine è fisso: più uomini prima, a parità l'id.
- **Solo disegno.** Nella simulazione gli eserciti restano separati: proprietari, comandanti, uomini e movimenti non
  cambiano.

### 3.2 Posizione e dimensione (tutte le fasce)

`game::fit_clear`. Ordine di piazzamento:
1. quelli in battaglia, che non si muovono (le linee della battaglia restano quelle);
2. il selezionato;
3. gli altri dal più forte.

Le zone vietate sono:
- i nomi degli Stati disegnati in questo fotogramma;
- le scene degli assedi e i loro segni;
- le formazioni già piazzate.

Per ogni formazione, nell'ordine chiesto (ridurre, poi spostare, infine la forma compatta):
1. **più piccola sul posto**: scala 1, 0,8, 0,65 delle figure (la targhetta resta leggibile alla sua misura);
2. **spostata poco**: accanto al nome toccato, entro 0,6 volte la dimensione della formazione;
3. **forma compatta**: lo stendardo della fascia mondiale (asta, bandiera nel colore dello Stato, targhetta con forza e
   «×N»), se trova posto entro due aste;
4. altrimenti resta dov'era alla scala più piccola: il nome dello Stato è comunque disegnato sopra.

I nomi non si spostano mai: il sistema cartografico resta quello della 2.4.

**Stendardi della fascia mondiale.** Evitano allo stesso modo i nomi e gli altri stendardi, solo spostandosi (sono già
piccoli). Sommano sempre tutti gli eserciti, anche quelli raggruppati come figure.

### 3.3 Identità degli Stati

Nessun colore o simbolo nuovo. Restano i segni già in uso:
- il colore dello Stato sulle figure, sul filo della targhetta e sulla bandiera;
- il segno di parte accanto alla targhetta (tuo, alleato, nemico).

Nessuna etichetta di testo per esercito.

## 4. Selezione

- **Disegno e dati separati.** Il disegno è separato dall'id. La scatola di clic è quella del disegno; l'id è quello del
  capo del gruppo.
- **Clic su un gruppo** (figure o stendardo): seleziona il capo, cioè il più forte; non una scelta a caso. Il pannello
  dell'esercito elenca «Insieme sulla mappa: N eserciti», ognuno con uomini e provincia e un pulsante «Seleziona»
  raggiungibile anche con Tab. Il gruppo resta elencato mentre si passa da un esercito all'altro.
- **Suggerimento.** Al passaggio del mouse dice «un clic e l'elenco nel pannello» invece di «avvicina la vista».
- **Livello attivo.** Fra 5 e 7,5 px per grado figure e stendardi convivono: il clic va al livello che ha più peso, e
  l'elenco è quello di quel livello.
- **Rotella e zoom.** Invariati.

## 5. Stabilità

- **Nessuno stato fra fotogrammi.** La disposizione è funzione dell'immagine del momento: niente cache, niente casualità.
- **A camera ferma.** Due report a 500 ms di distanza danno lo stesso hash.
- **Avanti e indietro con lo zoom.** Si ritrovano gli stessi hash a ogni passo.
- **Ricalcolo.** Ogni fotogramma, ma su una griglia spaziale (`BoxIndex`) invece che confrontando ogni coppia: il costo è
  nel rapporto sulle prestazioni.

## 6. Limiti

- **Densità estrema.** Nella fascia mondiale e continentale i nomi degli Stati sono molti e grandi: una parte degli
  stendardi e delle formazioni non trova posto e resta sopra un nome (sezione 3.2, punto 4). Le misure sono nel rapporto
  finale.
- **Nomi delle province.** Non sono zone vietate per gli eserciti: già prima di P1 erano loro a cedere (fase 2.4). Fare
  il contrario creerebbe un ciclo fra nomi ed eserciti.
- **Flotte.** Non ci sono flotte disegnate sulla mappa, quindi non sono trattate.
