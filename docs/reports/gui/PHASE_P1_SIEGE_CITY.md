# P1 — C01b: la città assediata e il nome della provincia

## 1. Causa

La scena dell'assedio (mura, tende, macchine) stava sempre sul punto della provincia, che è anche il punto del suo nome.
Era grande quanto il diorama della 2.x vuole: a 90 px per grado circa 400 px con il campo, più larga di molte province
europee. Nessun controllo con i nomi (`PHASE_P1_MAP_LEGIBILITY_AUDIT.md`, sezione 4).

## 2. Soluzione

Un piazzamento per ogni scena, nel fotogramma, prima degli eserciti che stanno davanti alle mura
(`src/app/miniature_ui.cpp`, funzioni pure in `src/game/map_legibility.*`).

### 2.1 Zone protette

- I nomi degli Stati disegnati in questo fotogramma.
- **Il nome di ogni provincia a questo zoom, disegnato o no**: si usa il riquadro del candidato, registrato prima del
  controllo che lo fa cedere agli eserciti. Così la città non dipende da ciò che gli eserciti lasciano libero, e non
  nasce un ciclo fra nomi ed eserciti da un fotogramma all'altro.
- Le scene e i segni già piazzati.
- Margine di 3 px.

### 2.2 Che cosa conta come città

Le mura, ogni pezzo del campo (tende, macchine) e il segno dell'assedio sopra le mura. Il segno è a dimensione fissa e
non si riduce con la scena (`FitRequest::top_fixed`).

**La linea tratteggiata dell'accerchiamento non conta**: è un filo sottile in trasparenza e può attraversare un nome.

### 2.3 Ordine dei tentativi (`game::fit_clear`)

1. **Riduzione sul posto**: scala 1, 0,8, 0,65, 0,5, 0,4. Non è una scala fissa per tutte: ogni provincia prende la più
   grande che lascia liberi i nomi.
2. **Spostamento**: per ogni scala, le posizioni subito sotto, sopra, a sinistra e a destra di ciascun nome toccato,
   dalla più vicina, entro 1,6 volte l'altezza della scena.
3. **Dentro la provincia**: uno spostamento vale solo se il centro della città e il terreno davanti alle mura sono
   ancora nella provincia, verificato con la selezione della mappa (`query_->pick`). Il campo può uscire, la città no.
4. **Ripiego**: se nessuna posizione è libera, la scena 3D non si disegna e resta il segno compatto dell'assedio
   (`war_ui.cpp`). È il disco con la torre e l'anello di avanzamento nei colori dell'assediante: diverso da quello della
   battaglia (spade incrociate) e assente per una città non assediata.

Gli eserciti davanti alle mura, la linea dell'accerchiamento, gli effetti (pietre, fumo) e i caduti seguono la città:
stessa posizione, stessa scala.

### 2.4 Il segno compatto

Anche il segno di ogni assedio senza scena (fascia continentale, o ripiego) evita i nomi:
- solo spostato, mai ridotto;
- fino a 90 px, quanto due righe del nome di uno Stato;
- solo dentro la sua provincia.

Se non trova posto resta dove era.

## 3. Comportamento per fascia di zoom

| Fascia (px per grado) | Scena 3D | Segno dell'assedio |
|---|---|---|
| Mondiale (< 5) e continentale (5–9) | no (dalla 2.15) | sì, lontano dai nomi se c'è posto |
| Regionale (9–40) | no (dalla 2.15) | sì, lontano dai nomi se c'è posto |
| Ravvicinata (≥ 40) | sì se c'è posto: la scala più grande libera, spostata dentro la provincia se serve | sopra le mura; da solo quando la scena non entra |

Le soglie vengono dalle dimensioni sullo schermo:
- la fascia ravvicinata è `MiniDetail::Near`, quella in cui le figure hanno la loro scala piena;
- la riduzione dipende da quanto spazio libero c'è fra i nomi in quel punto.

**Stabilità.** Il passaggio fra due scale è discreto e dipende solo dall'immagine del momento, non dalla storia. A camera
ferma il risultato è lo stesso a ogni fotogramma: il report `army layout` dà lo stesso hash. Tornando allo stesso zoom si
ritrova la stessa disposizione (`PHASE_P1_VISUAL_QA.md`).

## 4. Che cosa non cambia

- **Dati.** I dati dell'assedio e la simulazione sono solo letti.
- **Selezione della provincia.** Il clic sulla mappa usa la provincia sotto il cursore, non il disegno.
- **Selezione dell'assedio.** Il clic sul segno apre il pannello, come prima: la scatola di clic segue il segno dove è
  disegnato.

## 5. Limiti

- **La scena entra raramente da vicino.** Nelle province piccole e fitte di nomi (Svizzera, Anatolia centrale) a 90–160 px
  per grado la scena con il campo non trova posto nemmeno a 0,4, e compare il segno. Le misure sono nel rapporto finale.
- **Lo spostamento quasi mai serve.** Dove la scala ridotta non basta, una posizione libera per un riquadro così grande di
  solito non c'è nemmeno dentro la provincia.
- **La linea dell'accerchiamento** può attraversare un nome (scelta dichiarata sopra).
- **Gli eserciti davanti alle mura** seguono la città ma non entrano nel suo riquadro: evitano i nomi degli Stati come
  ogni altro esercito (`PHASE_P1_ARMY_DENSITY.md`).
