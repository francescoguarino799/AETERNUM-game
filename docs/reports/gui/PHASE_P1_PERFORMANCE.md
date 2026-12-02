# P1 — Prestazioni

## 1. Misura

`artifacts/phase-p1-map-legibility/scripts/benchp1.sh` con le scene di `p1_bench.txt`:
- la stessa partita delle schermate (100 giorni, tre assedi);
- 300 fotogrammi per scena, in pausa;
- 1920×1080 nascosta, scala 100 %, `--no-vsync`, senza audio.

Tre varianti, alternate in tre giri nella stessa sessione, con la macchina altrimenti ferma:

| Variante | Binario |
|---|---|
| prima di P1 | la build Release prima di P1, conservata come `build/release/bin/aeternum_before_p1.exe` |
| layout spento | la build finale con `army layout off`: stesso disegno di prima, stesso codice nuovo intorno |
| layout acceso | la build finale come la usa il giocatore |

`bench` misura:
- il fotogramma intero, fra due `glFinish`;
- da P1, il tempo CPU di `draw_armies`: figure, stendardi, scene, segni, scatole di clic e hover;
- dentro, il tempo del layout di P1: posizioni delle città, dei segni, gruppi, adattamento di formazioni e stendardi,
  indice spaziale.

La selezione al clic (`army_click`) avviene solo al clic e non è nel fotogramma. L'hover è nel tempo degli eserciti.

Log e tabelle: `artifacts/phase-p1-map-legibility/benchmarks/` (`summary.md` da `summarize_benchp1.js`).

## 2. Eserciti e layout (CPU, ms; media dei 3 giri, fra parentesi il minimo e il massimo)

| Scena | spento: eserciti media | acceso: eserciti media | acceso: eserciti p95 | acceso: layout media | acceso: layout p95 |
|---|---|---|---|---|---|
| mondiale, 7 px/grado | 3,40 (2,95–3,95) | 3,87 (3,42–4,16) | 7,52 | 0,98 (0,87–1,05) | 1,69 |
| regionale, 30 | 2,88 (2,64–3,35) | 3,32 (2,42–5,04) | 6,68 | 0,60 (0,42–0,92) | 1,04 |
| Balcani, 36 | 2,99 (2,40–3,37) | 2,53 (2,03–3,36) | 4,87 | 0,32 (0,27–0,41) | 0,56 |
| Tirana con la scena, 90 | 2,45 (2,20–2,72) | 2,51 (2,26–2,74) | 5,56 | 0,63 (0,56–0,76) | 0,98 |
| Zurigo, 160 | 2,49 (2,12–3,01) | 2,07 (1,75–2,58) | 5,08 | 0,23 (0,19–0,30) | 0,40 |
| tre assedi, 45 | 2,17 (1,98–2,48) | 3,02 (2,25–3,87) | 6,25 | 0,59 (0,42–0,78) | 1,14 |

**Il layout costa da 0,2 a 1,0 ms in media, al massimo 1,7 ms al 95° percentile**, il caso peggiore alla fascia mondiale
con 85 eserciti.

Gli eserciti in totale vanno da −0,5 a +0,9 ms rispetto al layout spento. Dove un esercito diventa stendardo o una scena
cede al segno, il disegno costa meno e compensa il calcolo.

## 3. Fotogramma intero (ms, media dei 3 giri)

| Scena | prima di P1 | layout spento | layout acceso |
|---|---|---|---|
| mondiale, 7 | 43,44 (41,95–44,91) | 47,66 (44,85–52,68) | 46,83 (41,68–49,44) |
| regionale, 30 | 45,02 (38,61–48,98) | 45,86 (43,09–50,46) | 47,86 (37,96–66,02) |
| Balcani, 36 | 43,16 (39,41–45,21) | 44,28 (39,79–48,35) | 40,22 (36,44–47,55) |
| Tirana, 90 | 35,08 (31,68–37,17) | 37,74 (35,78–39,47) | 33,39 (30,42–38,83) |
| Zurigo, 160 | 35,20 (32,64–39,70) | 42,79 (39,54–48,74) | 36,74 (33,16–43,81) |
| tre assedi, 45 | 41,11 (36,86–44,18) | 36,11 (33,59–39,13) | 39,46 (34,28–45,56) |

**Nessuna regressione distinguibile dal rumore.** Le medie delle tre varianti si incrociano: «acceso» è a volte più
veloce, a volte più lento di «prima», e gli intervalli dei giri si sovrappongono in ogni scena.

Il fotogramma intero (35–48 ms) è dominato dalla GPU integrata a 1920×1080 con la mappa a piena vista. Le differenze di
qualche millisecondo fra varianti sono dello stesso ordine della variazione fra un giro e l'altro (fino a 28 ms nella
scena regionale).

## 4. Una prima misura scartata

La prima serie è in `benchmarks/first_run_with_dense_index/`. Con le scene degli assedi da vicino il layout costava
2,6–2,9 ms in media (eserciti +1,4–1,7 ms rispetto a spento). La causa era nel mio codice:
- l'indice dei nomi protetti riceveva i riquadri di **tutte** le province del mondo a quello zoom, non solo quelli sullo
  schermo;
- l'indice era copiato per ogni assedio e per ogni segno.

Corretto (solo i riquadri sullo schermo, un indice condiviso), la misura qui sopra è stata rifatta da capo sul binario
finale.

## 5. Le scene già misurate nelle fasi precedenti

Il banco della 2.14 e della 2.15 (pannello della nazione, `bench214.sh`) non è stato ripetuto. Quelle scene hanno il
pannello aperto a 22 px per grado con gli eserciti in vista: il costo aggiunto è quello del layout, misurato qui sopra
nelle stesse fasce, al massimo circa 1 ms in media.

## 6. Limiti

- **Una sola macchina** (Intel UHD 770).
- **GPU** non misurata a parte: P1 non aggiunge disegno, ne toglie dove una formazione diventa stendardo o una scena cede
  al segno.
- **Partita in pausa.** Con il tempo che scorre il layout si ricalcola a ogni fotogramma come in pausa (nessuna cache):
  stesso costo.
