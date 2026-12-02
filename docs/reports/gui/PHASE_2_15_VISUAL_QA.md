# Fase 2.15 — Controllo visivo

## 1. Matrice delle schermate

Build Release finale, finestra nascosta, script `artifacts/phase-2.15/scripts/s215_views.txt` lanciato da `run215.sh`:
- Impero ottomano dopo 80 giorni;
- menu, cinque mappe e vista ravvicinata;
- pannello dell'esercito, registro, aiuto F1, pannello della nazione, pausa.

Ogni esecuzione ha la sua cartella dei salvataggi nuova (una copia della fixture, mai i salvataggi del giocatore).

| Dimensione | Scala | Prima (Release 2.14, prima delle modifiche) | Dopo | Esito dello script |
|---|---|---|---|---|
| 1280×720 | 150 % | 12 | 12 | exit 0, 0 errori |
| 1366×768 | 120 % | — | 12 | exit 0, 0 errori |
| 1920×1080 | 100 % | 12 | 12 + 3 (assedio, `s215_siege`) | exit 0, 0 errori |
| 2560×1440 | 150 % | — | 12 | exit 0, 0 errori |

In tutto le schermate «dopo» sono 51 PNG in `artifacts/phase-2.15/screens/after/`, le «prima» 24 PNG in `before/`.

Le viste della 2.14 (`s214_views`) rifatte sulla build finale, alle stesse quattro dimensioni, sono 80 PNG in `after_s214/`.
Coprono: menu, scenari, nazioni, salva, carica, HUD, pannelli, guerra, diplomazia, opzioni, focus, finestre, notifiche.
Exit 0 e 0 errori a ogni dimensione. Le schermate della 2.14 in `artifacts/phase-2.14/screens/` non sono state
sovrascritte.

**Il 125 % non è stato provato.** La scala dell'interfaccia non ha quel passo (… 115, 120, 130 …): 1366×768 usa il 120 %,
il più vicino. Le schermate «prima» sono a due dimensioni sole: le altre due sono state fatte solo dopo.

## 2. Che cosa ho guardato

Le schermate sono state aperte e guardate una per una da me (Claude), non da una persona.

| Schermata | Dimensioni guardate | Esito |
|---|---|---|
| Menu principale | 2560 | «Continua» con l'icona nuova; colonna invariata |
| Mappa economica | 1920 prima e dopo | diorama dell'assedio sparito a zoom continentale, segno compatto presente (C01) |
| Vista ravvicinata, politica | 2560 | nomi e confini leggibili; eserciti e bandiere coprono parte di «Impero ottomano» (C04, aperto) |
| Assedio a tre zoom | 1920 | segno a 22 e 30 px/grado, città a 90; da vicino copre «Contea di Württemberg» (C01b, aperto) |
| Pannello dell'esercito + della nazione | 1920, 1366 | filo d'oro unico; nessun taglio; i pulsanti in fondo scorrono a 1366 |
| Registro + esercito | 1280 | due pannelli impilati, nessuna sovrapposizione |
| Aiuto F1 | 1366 | tabella leggibile, scorre. «0 fps» nell'intestazione: probabilmente il contatore nella finestra nascosta degli script (non verificato); da controllare in una finestra vera |
| Selezione della nazione (`after_s214`) | 1280 | pannelli con il filo, nessuna sovrapposizione |
| Domanda «Abbandonare la partita?» sopra la pausa (`after_s214`) | 1280 | due finestre, entrambe con l'ornamento; focus su «Annulla» |
| Pausa | 1280, 2560 | ornamento della finestra presente (losanghe, doppia linea); suggerimento a destra della voce |

## 3. Riepilogo dei problemi

| Id | Gravità | Stato |
|---|---|---|
| C01 diorama da lontano | alta | corretto |
| A08 ornamento ripetuto | media | corretto |
| Icona di «Continua» uguale all'evoluzione | bassa | corretto |
| C01b diorama da vicino sopra il nome | media | aperto |
| C04 densità delle miniature | media | aperto |
| «0 fps» nelle schermate nascoste | bassa | aperto, da verificare |

## 4. Accessibilità

Nessun colore, contrasto o dimensione del testo è cambiato. Il filo dei pannelli usa `accent.gold` al 60 % su
`surface.primary`: è un bordo decorativo, non porta informazione, e il focus da tastiera resta il contorno pieno della
2.14 (visibile nelle pause: «Riprendi»). `node scripts/ui/contrast_check.js` (41 coppie): vedi `PHASE_2_15_REPORT.md`.
